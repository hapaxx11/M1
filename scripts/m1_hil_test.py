#!/usr/bin/env python3
"""Run self-contained single-M1 HIL tests and optionally update a PR checklist."""

from __future__ import annotations

import argparse
import hashlib
from dataclasses import dataclass
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import time
from typing import Callable
import zlib

import m1_resume
import m1_ux_audit
from m1_hil import (
    BUTTONS, HILSkip, M1Hil, assert_active_firmware, connect, flash_host,
    firmware_crc_extension, firmware_version, write_png,
    FW_CONFIG_MAGIC, FW_CONFIG_OFFSET, RpcNackError,
)
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.append_crc32 import stm32_crc32
from m1_bt_menu_audit import run as run_bt_menu_tree
from m1_bt_menu_audit import (
    _audit_path, _reboot_menu, _open_apps_menu, _reboot_main,
    _click, _frame, _title_crc,
)
from m1_misc_menu_audit import run as run_misc_menu_tree
from m1_nfc_menu_audit import run as run_nfc_menu_tree
from m1_rfid_menu_audit import run as run_rfid_menu_tree
from m1_rfid_menu_audit import run_read_stability
from m1_settings_menu_audit import run as run_settings_menu_tree
from m1_settings_menu_audit import _audit_lcd_row, _reboot_settings
from m1_subghz_menu_audit import run as run_subghz_menu_tree
from m1_subghz_menu_audit import _audit_receiver_config as audit_subghz_receiver_config
from m1_bt_menu_audit import _reboot_menu as reboot_subghz_menu
from m1_text_scroll_audit import run as run_text_scroll_audit
from m1_tx_menu_audit import run as run_tx_menu_tree
from m1_wifi_menu_audit import run as run_wifi_menu_tree
from m1_wifi_menu_audit import _open_main_menu, _wait_change, _wait_title
from m1_wifi_menu_audit import run_boot_autoconnect_toggle

RESULT_START = "<!-- M1_HIL_RESULTS:START -->"
RESULT_END = "<!-- M1_HIL_RESULTS:END -->"
@dataclass(frozen=True)
class HilCase:
    test_id: str
    title: str
    run: Callable[[M1Hil, Path], str]


def click(client: M1Hil, name: str, count: int = 1) -> None:
    client.click(BUTTONS[name], count=count)


def write_redacted_capture(path: Path, framebuffer: bytes) -> None:
    redacted = bytearray(framebuffer)
    for x in range(128):
        for y in range(10, 64):
            redacted[x + (y // 8) * 128] &= ~(1 << (y % 8)) & 0xFF
    path.parent.mkdir(parents=True, exist_ok=True)
    path.with_suffix(".fb").write_bytes(redacted)
    write_png(path, bytes(redacted), scale=4)


def capture(client: M1Hil, directory: Path, name: str) -> bytes:
    framebuffer = client.request(0x13, {0x12}, timeout=8)
    if len(framebuffer) != 1024 or len(set(framebuffer)) < 2:
        raise AssertionError(f"{name}: framebuffer is missing or blank")
    write_redacted_capture(directory / f"{name}.png", framebuffer)
    return framebuffer


def title_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(10)
        for x in range(96)
    )
    return zlib.crc32(region)


def config_modulation_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(36, 44)
        for x in range(48, 112)
    )
    return zlib.crc32(region)


SUBGHZ_MOD_PRESET_COUNT = 9


def config_set_modulation(
    client: M1Hil, artifacts: Path, prefix: str, target_crc: int
) -> None:
    for _ in range(SUBGHZ_MOD_PRESET_COUNT):
        current = capture(client, artifacts, prefix)
        if config_modulation_crc(current) == target_crc:
            return
        click(client, "right")
    raise AssertionError(f"{prefix}: modulation setting did not reach target")


def bottom_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(52, 64)
        for x in range(128)
    )
    return zlib.crc32(region)


def assert_title(framebuffer: bytes, expected: int | tuple[int, ...], label: str) -> None:
    accepted = (expected,) if isinstance(expected, int) else expected
    if title_crc(framebuffer) not in accepted:
        raise AssertionError(f"{label}: unexpected screen identity")


def capture_until_change(
    client: M1Hil,
    directory: Path,
    name: str,
    previous: bytes,
    timeout_s: float,
    started: float | None = None,
) -> bytes:
    deadline = time.monotonic() + timeout_s if started is None else started + timeout_s
    while True:
        if time.monotonic() >= deadline:
            raise AssertionError(f"{name}: screen did not change within {timeout_s:.1f} s")
        current = capture(client, directory, name)
        if current != previous:
            if time.monotonic() > deadline:
                raise AssertionError(f"{name}: screen changed after {timeout_s:.1f} s")
            return current
        time.sleep(0.1)


def capture_until_title_change(
    client: M1Hil,
    directory: Path,
    name: str,
    previous: bytes,
    timeout_s: float,
) -> bytes:
    deadline = time.monotonic() + timeout_s
    previous_crc = title_crc(previous)
    while time.monotonic() < deadline:
        current = capture(client, directory, name)
        if title_crc(current) != previous_crc:
            return current
        time.sleep(0.1)
    raise AssertionError(f"{name}: frequency did not advance within {timeout_s:.1f} s")


def open_wifi(client: M1Hil) -> None:
    click(client, "ok")
    click(client, "down", 5)
    click(client, "ok")


def open_bluetooth(client: M1Hil) -> None:
    click(client, "ok")
    click(client, "down", 6)
    click(client, "ok")


def exercise_scene(
    client: M1Hil,
    artifacts: Path,
    prefix: str,
    active_title: int,
    menu_title: int,
    enter: Callable[[], None],
    entry_timeout_s: float,
    exit_timeout_s: float = 2.0,
    active_dwell_s: float = 0.0,
) -> str:
    before = capture(client, artifacts, f"{prefix}-before")
    started = time.monotonic()
    enter()
    active = capture_until_change(
        client, artifacts, f"{prefix}-active", before, entry_timeout_s, started
    )
    entry_ms = (time.monotonic() - started) * 1000
    assert_title(active, active_title, f"{prefix} entry")
    if active_dwell_s > 0.0:
        time.sleep(active_dwell_s)
        active = capture(client, artifacts, f"{prefix}-dwell")
        assert_title(active, active_title, f"{prefix} watchdog dwell")

    started = time.monotonic()
    click(client, "back")
    menu = capture_until_change(
        client, artifacts, f"{prefix}-menu", active, exit_timeout_s, started
    )
    exit_ms = (time.monotonic() - started) * 1000
    assert_title(menu, menu_title, f"{prefix} exit")

    started = time.monotonic()
    click(client, "ok")
    reentry = capture_until_change(
        client, artifacts, f"{prefix}-reentry", menu, entry_timeout_s, started
    )
    assert_title(reentry, active_title, f"{prefix} re-entry")
    started = time.monotonic()
    click(client, "back")
    cleanup = capture_until_change(
        client, artifacts, f"{prefix}-cleanup", reentry, exit_timeout_s, started
    )
    assert_title(cleanup, menu_title, f"{prefix} cleanup")
    client.info()
    return f"entry {entry_ms:.0f} ms, exit {exit_ms:.0f} ms, re-entry passed"


def run_wifi_airtime(client: M1Hil, artifacts: Path) -> str:
    open_wifi(client)
    click(client, "down")
    click(client, "ok")
    click(client, "down", 2)
    return exercise_scene(
        client, artifacts, "airtime", 0x7AA840B8, 0x04E3CD9B,
        lambda: click(client, "ok"), 5.0
    )


def run_wifi_peer_link(client: M1Hil, artifacts: Path) -> str:
    open_wifi(client)
    click(client, "down", 5)
    return exercise_scene(
        client, artifacts, "peer-link", 0x711B2521, 0x95F7D22C,
        lambda: click(client, "ok"), 3.0
    )


def run_ble_signal_finder(client: M1Hil, artifacts: Path) -> str:
    open_bluetooth(client)
    click(client, "down")
    return exercise_scene(
        client, artifacts, "signal-finder", 0x61785B04, 0xCC15BF52,
        lambda: click(client, "ok"), 5.0
    )


def run_ble_gatt_discovery(client: M1Hil, artifacts: Path) -> str:
    open_bluetooth(client)
    click(client, "down", 10)
    return exercise_scene(
        client, artifacts, "gatt-discovery", (0x48976E86, 0xEECE126F), 0xCC15BF52,
        lambda: click(client, "ok"), 8.0
    )


def run_ble_airtag_monitor(client: M1Hil, artifacts: Path) -> str:
    open_bluetooth(client)
    click(client, "down", 4)
    click(client, "ok")
    click(client, "down", 4)
    return exercise_scene(
        client, artifacts, "airtag-monitor", 0xD5605F26, 0x2F13F597,
        lambda: click(client, "ok"), 10.0, 3.0
    )


def run_ble_spam(client: M1Hil, artifacts: Path) -> str:
    open_bluetooth(client)
    click(client, "down", 5)
    click(client, "ok")
    menu = capture(client, artifacts, "ble-spam-menu")
    click(client, "ok")
    picker = capture_until_change(
        client, artifacts, "ble-spam-unified-picker", menu, 3.0
    )

    started = time.monotonic()
    click(client, "ok")
    active = capture_until_change(
        client, artifacts, "ble-spam-active", picker, 10.0, started
    )
    assert_title(active, 0x58EA5A94, "ble-spam entry")
    entry_ms = (time.monotonic() - started) * 1000
    time.sleep(17.0)
    active = capture(client, artifacts, "ble-spam-dwell")
    assert_title(active, 0x58EA5A94, "ble-spam watchdog dwell")

    started = time.monotonic()
    click(client, "back")
    stopped = capture_until_change(
        client, artifacts, "ble-spam-stopped", active, 3.0, started
    )
    assert_title(stopped, 0x58EA5A94, "ble-spam stop")
    exit_ms = (time.monotonic() - started) * 1000

    click(client, "ok")
    active = capture_until_change(
        client, artifacts, "ble-spam-restarted", stopped, 10.0
    )
    assert_title(active, 0x58EA5A94, "ble-spam restart")
    click(client, "back")
    cleanup = capture_until_change(
        client, artifacts, "ble-spam-cleanup", active, 3.0
    )
    assert_title(cleanup, 0x58EA5A94, "ble-spam cleanup")
    client.info()
    return f"entry {entry_ms:.0f} ms, exit {exit_ms:.0f} ms, active stop/restart passed"


def run_wifi_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_wifi_menu_tree(client)


def run_wifi_boot_autoconnect(client: M1Hil, artifacts: Path) -> str:
    return run_boot_autoconnect_toggle(client)


def run_bt_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_bt_menu_tree(client)


def run_rfid_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_rfid_menu_tree(client)


def run_rfid_read_stability_case(client: M1Hil, artifacts: Path) -> str:
    return run_read_stability(client)


def run_nfc_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_menu_tree(client)


def run_settings_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_settings_menu_tree(client)


def run_settings_show_keys(client: M1Hil, artifacts: Path) -> str:
    client = _reboot_settings(client)
    _audit_lcd_row(client, 12)
    return "Show Keys navigation, toggle, and restore passed"


def run_settings_text_scroll(client: M1Hil, artifacts: Path) -> str:
    return run_text_scroll_audit(client)


def run_misc_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_misc_menu_tree(client)


def run_subghz_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_subghz_menu_tree(client)


def run_tx_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_tx_menu_tree(client)


def reconnect_after_bank_swap(client: M1Hil) -> None:
    port = client.port.port
    baud = client.port.baudrate
    client.close()
    fresh = connect(port, baud, timeout=30)
    client.port = fresh.port
    client.sequence = fresh.sequence


def reboot_and_reconnect(client: M1Hil) -> None:
    try:
        client.request(0x05, timeout=5)
    except (OSError, RuntimeError, TimeoutError, ValueError):
        pass
    reconnect_after_bank_swap(client)


def run_c3_firmware_flash(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    c3_path = Path(os.environ.get("M1_C3_FIRMWARE", ""))
    hapax_path = Path(os.environ.get("M1_HAPAX_FIRMWARE", ""))
    if not c3_path.is_file() or not hapax_path.is_file():
        raise HILSkip("C3 and Hapax firmware fixtures are required")

    c3_image = c3_path.read_bytes()
    hapax_image = hapax_path.read_bytes()
    firmware_version(c3_image)
    firmware_crc_extension(c3_image)
    firmware_version(hapax_image)

    c3_flash_succeeded = False
    try:
        flash_host(client, c3_path, verify_crc_extension=True)
        c3_flash_succeeded = True
        reconnect_after_bank_swap(client)
        assert_active_firmware(client, c3_image)
    finally:
        if not c3_flash_succeeded:
            reboot_and_reconnect(client)
        else:
            try:
                client.info()
            except (OSError, RuntimeError, TimeoutError, ValueError):
                reconnect_after_bank_swap(client)
        flash_host(client, hapax_path)
        reconnect_after_bank_swap(client)
        assert_active_firmware(client, hapax_image)
    return "C3 CRC verification and boot passed; Hapax firmware restored"


OPT_IN_CASE_IDS = frozenset({
    "ble-spam", "tx-menu-audit", "subghz-flex4-tx-rx", "subghz-weather-station-rx",
    "c3-firmware-flash", "stm32-ota-catalog", "esp32-ota-catalog",
})


def select_cases(cases: tuple[HilCase, ...], requested: list[str] | None) -> list[HilCase]:
    if requested:
        return [case for case in cases if case.test_id in requested]
    return [case for case in cases if case.test_id not in OPT_IN_CASE_IDS]
def open_subghz_read(client: M1Hil) -> None:
    click(client, "ok")
    click(client, "ok")
    click(client, "ok")


def run_subghz_proto_pirate_recovery(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for _ in range(2):
        client = _reboot_menu(client, 0)
        _audit_path(client, (4, 5, 6), False, 8.0)
    client.info()
    return "Proto Pirate recovery entry, file-browser cancel, and re-entry passed"


def run_subghz_read_raw_start(client: M1Hil, artifacts: Path) -> str:
    client = reboot_subghz_menu(client, 0)
    click(client, "down")
    click(client, "ok")
    first = capture(client, artifacts, "read-raw-start")
    if bottom_crc(first) != 0xD57273C9:
        raise AssertionError("fresh Read Raw did not open in Start/REC mode")
    click(client, "ok")
    time.sleep(1)
    click(client, "ok")
    click(client, "left")
    click(client, "back")
    click(client, "ok")
    second = capture(client, artifacts, "read-raw-reentry")
    if bottom_crc(second) != 0xD57273C9:
        raise AssertionError("Read Raw re-entry did not restore Start/REC mode")
    click(client, "back")
    client.info()
    return "fresh entry and re-entry both open in Start/REC mode"


def restore_subghz_modulation_from_location(client: M1Hil, artifacts: Path,
                                            original_crc: int, location: str) -> None:
    if location == "config":
        click(client, "back")
        location = "read"
    if location == "read":
        click(client, "back")
        location = "menu"
    if location == "tuner":
        click(client, "back", 3)
        location = "menu"
    if location == "menu":
        click(client, "back")
    open_subghz_read(client)
    click(client, "left")
    click(client, "down", 3)
    config_set_modulation(client, artifacts, "subghz-restore-mod", original_crc)
    click(client, "back")
    click(client, "back")


def restore_subghz_modulation(client: M1Hil, artifacts: Path,
                              original_crc: int, location: str) -> None:
    try:
        restore_subghz_modulation_from_location(client, artifacts, original_crc, location)
    except (AssertionError, OSError, RuntimeError, TimeoutError, ValueError):
        port = client.port.port
        baud = client.port.baudrate
        try:
            client.request(0x05, timeout=5)
        except (OSError, RuntimeError, TimeoutError):
            pass
        client.close()
        fresh = connect(port, baud, timeout=20)
        client.port = fresh.port
        client.sequence = fresh.sequence
        _open_main_menu(client)
        restore_subghz_modulation_from_location(client, artifacts, original_crc, "main")


def run_subghz_fsk_tuner_stability(client: M1Hil, artifacts: Path) -> str:
    open_subghz_read(client)
    click(client, "left")
    click(client, "down", 3)
    location = "config"
    original = capture(client, artifacts, "fsk-original-mod")
    original_crc = config_modulation_crc(original)
    try:
        config_set_modulation(client, artifacts, "fsk-select-fm238", 0x36647CD5)
        click(client, "back")
        location = "read"
        click(client, "back")
        location = "menu"
        click(client, "down", 4)
        click(client, "ok")
        click(client, "down", 5)
        click(client, "ok")
        click(client, "down", 2)
        click(client, "ok")
        location = "tuner"
        time.sleep(3)
        capture(client, artifacts, "fsk-tuner-stable")
        client.info()
    finally:
        restore_subghz_modulation(client, artifacts, original_crc, location)
    return "FM238 tuner remained responsive; original modulation restored"


def run_subghz_profile_stability(client: M1Hil, artifacts: Path, profile_index: int) -> str:
    labels = ("AM270", "AM650", "FM238", "FM476", "FM12K", "MSK100K", "GFSK10K", "FM24K", "HondaFM")
    open_subghz_read(client)
    click(client, "left")
    click(client, "down", 3)
    location = "config"
    original = capture(client, artifacts, "profile-original-mod")
    original_crc = config_modulation_crc(original)
    try:
        config_set_modulation(client, artifacts, "profile-select-am270", 0x7F90BE40)
        if profile_index:
            click(client, "right", profile_index)
        configured = capture(client, artifacts, "profile-config")
        if profile_index and config_modulation_crc(configured) == 0x7F90BE40:
            raise AssertionError("profile did not advance from AM270")
        click(client, "back")
        location = "read"
        time.sleep(1)
        capture(client, artifacts, "profile-read-stable")
        client.info()
    finally:
        restore_subghz_modulation(client, artifacts, original_crc, location)
    return f"{labels[profile_index]} Read remained responsive; original modulation restored"


def run_subghz_flex4_tx_rx(client: M1Hil, artifacts: Path) -> str:
    for baud, changes in ((3200, 2), (6400, 3)):
        location = "actions"
        try:
            client = reboot_subghz_menu(client, 0)
            click(client, "down", 5)
            click(client, "ok")
            click(client, "down")
            click(client, "ok")
            location = "compose"
            click(client, "right", changes)
            click(client, "down", 6)
            click(client, "ok")
            review = capture(client, artifacts, f"flex4-{baud}-review")
            click(client, "ok")
            location = "sending"
            sending = capture_until_change(
                client, artifacts, f"flex4-{baud}-sending", review, 4.0
            )
            capture_until_change(
                client, artifacts, f"flex4-{baud}-result", sending, 12.0
            )
            location = "result"
            click(client, "ok")
            location = "actions"
            click(client, "back")
            location = "menu"
            click(client, "back")
            location = "main"
            response = client.request(
                0x60, {0x61}, f"mtest 65 {baud}".encode(), timeout=10
            )
            if b"FLEX4 LOOPBACK OK" not in response:
                raise AssertionError(f"FLEX4 {baud} on-target decode loopback failed")
            client.info()
        finally:
            if location in {"compose", "sending", "result"}:
                click(client, "back")
                location = "actions"
            if location == "actions":
                click(client, "back")
                location = "menu"
            if location == "menu":
                click(client, "back")
    return "3200/6400 RF TX completed; on-target digital decode passed (not self-RF reception)"


def pager_modulation_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(12, 52)
        for x in range(60, 124)
    )
    return zlib.crc32(region)


def run_subghz_pager_profiles(client: M1Hil, artifacts: Path) -> str:
    location = "actions"
    try:
        client = reboot_subghz_menu(client, 0)
        click(client, "down", 5)
        click(client, "ok")
        capture(client, artifacts, "pager-actions")
        click(client, "down", 2)
        click(client, "ok")
        location = "config"
        seen = set()
        entered = set()
        for index in range(6):
            if index:
                click(client, "right")
            click(client, "down")
            time.sleep(0.75)
            frame = capture(client, artifacts, f"pager-profile-{index}")
            seen.add(pager_modulation_crc(frame))
            click(client, "back")
            location = "actions"
            click(client, "ok")
            location = "receiver"
            time.sleep(0.5)
            receiver_frame = capture(client, artifacts, f"pager-receiver-{index}")
            entered.add(title_crc(receiver_frame))
            client.info()
            click(client, "back")
            location = "actions"
            if index + 1 < 6:
                click(client, "down", 2)
                click(client, "ok")
                location = "config"
        if len(seen) != 6 or len(entered) != 6:
            raise AssertionError("pager modulation picker or receiver did not cover six distinct RX profiles")
        click(client, "back")
        location = "menu"
    finally:
        if location == "config" or location == "receiver":
            click(client, "back")
            location = "actions"
        if location == "actions":
            click(client, "back")
            location = "menu"
        if location == "menu":
            click(client, "back")
    return "all six pager RX profiles configured and re-entered cleanly; live RF decoding not exercised"


def run_subghz_smart_scan_config(client: M1Hil, artifacts: Path) -> str:
    open_subghz_read(client)
    click(client, "left")
    click(client, "down", 2)
    before = capture(client, artifacts, "smart-scan-before")
    click(client, "right")
    changed = capture(client, artifacts, "smart-scan-changed")
    if changed == before:
        raise AssertionError("Smart Scan toggle did not change the Config row")
    click(client, "right")
    restored = capture(client, artifacts, "smart-scan-restored")
    if restored != before:
        raise AssertionError("Smart Scan did not restore its original value")
    click(client, "back")
    click(client, "back")
    client.info()
    return "Smart Scan toggled and restored; Read exited cleanly"


def run_subghz_proto_pirate_scan_config(client: M1Hil, artifacts: Path) -> str:
    client = reboot_subghz_menu(client, 0)
    click(client, "down", 4)
    click(client, "ok")
    click(client, "down", 5)
    click(client, "ok")
    click(client, "ok")
    click(client, "left")
    try:
        for row in ("hopping", "smart-scan"):
            click(client, "down")
            before = capture(client, artifacts, f"proto-pirate-{row}-before")
            click(client, "right")
            try:
                changed = capture(client, artifacts, f"proto-pirate-{row}-changed")
                if changed == before:
                    raise AssertionError(f"Proto Pirate {row} did not change")
            finally:
                click(client, "right")
            restored = capture(client, artifacts, f"proto-pirate-{row}-restored")
            if restored != before:
                raise AssertionError(f"Proto Pirate {row} did not restore")
    finally:
        click(client, "back")
        click(client, "back")
    client.info()
    return "Proto Pirate hopping and Smart Scan toggled and restored"


WEATHER_DECODE_TIMEOUT_S = 250.0


def weather_pixel(framebuffer: bytes, x: int, y: int) -> int:
    return (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1


def weather_decoded_list_visible(framebuffer: bytes) -> bool:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    background = weather_pixel(framebuffer, 0, 13)
    return all(
        weather_pixel(framebuffer, x, y) != background
        for y in range(14, 26)
        for x in (0, 127)
    )


def weather_hopping_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        weather_pixel(framebuffer, x, y)
        for y in range(20, 28)
        for x in range(48, 112)
    )
    return zlib.crc32(region)


def weather_hopping_enabled(framebuffer: bytes) -> bool:
    value_crc = weather_hopping_crc(framebuffer)
    if value_crc == 0x8C1E8DDC:
        return True
    if value_crc == 0x6B03AD40:
        return False
    raise AssertionError("Weather Config Hopping value is unreadable")


def set_weather_hopping(client: M1Hil, enabled: bool) -> None:
    if weather_hopping_enabled(weather_frame(client)) != enabled:
        click(client, "right")
    if weather_hopping_enabled(weather_frame(client)) != enabled:
        raise AssertionError("Weather Config Hopping did not reach the requested state")


def weather_frame(client: M1Hil) -> bytes:
    framebuffer = b""
    for attempt in range(3):
        try:
            framebuffer = client.request(0x13, {0x12}, timeout=8)
            break
        except TimeoutError:
            if attempt == 2:
                raise AssertionError("weather receive polling: response timed out") from None
        except (OSError, RuntimeError, ValueError):
            raise AssertionError("weather receive polling: invalid response or connection error") from None
    if len(framebuffer) != 1024 or len(set(framebuffer)) < 2:
        raise AssertionError("Weather Station display is missing or blank")
    return framebuffer


def wait_for_weather_menu(client: M1Hil, expected_title: int,
                          timeout_s: float = 8.0) -> bytes:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        frame = weather_frame(client)
        if title_crc(frame) == expected_title:
            return frame
        time.sleep(0.1)
    raise AssertionError("Weather Station exit did not reach the Sub-GHz menu")


def wait_for_weather_receiver(client: M1Hil, menu_title: int,
                              expected_bottom: int | None = None,
                              timeout_s: float = 8.0) -> bytes:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        frame = weather_frame(client)
        if (title_crc(frame) != menu_title and
                (expected_bottom is None or bottom_crc(frame) == expected_bottom)):
            return frame
        time.sleep(0.1)
    raise AssertionError("Weather Station receiver identity did not render")


def wait_for_weather_decode(client: M1Hil, initial: bytes,
                            timeout_s: float = WEATHER_DECODE_TIMEOUT_S) -> None:
    del initial
    selected_frames = 0
    observed_empty = False
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if weather_decoded_list_visible(weather_frame(client)):
            if observed_empty:
                selected_frames += 1
                if selected_frames == 2:
                    return
        else:
            observed_empty = True
            selected_frames = 0
        time.sleep(0.25)
    raise AssertionError("no weather station decoded within the bounded receive window")


def restore_weather_hopping(client: M1Hil, location: str, menu_title: int,
                            receiver_bottom: int, original_enabled: bool) -> None:
    if location == "config":
        set_weather_hopping(client, original_enabled)
        click(client, "back")
        wait_for_weather_receiver(client, menu_title, expected_bottom=receiver_bottom)
        location = "receiver"
    if location == "receiver":
        click(client, "back")
        wait_for_weather_menu(client, menu_title)
    click(client, "ok")
    wait_for_weather_receiver(client, menu_title, expected_bottom=receiver_bottom)
    click(client, "left")
    click(client, "down")
    set_weather_hopping(client, original_enabled)
    click(client, "back")
    wait_for_weather_receiver(client, menu_title, expected_bottom=receiver_bottom)
    click(client, "back")
    wait_for_weather_menu(client, menu_title)


def run_subghz_weather_station(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    client = reboot_subghz_menu(client, 0)
    menu = weather_frame(client)
    menu_title = title_crc(menu)
    click(client, "down", 8)
    click(client, "ok")
    initial = wait_for_weather_receiver(client, menu_title)
    receiver_bottom = bottom_crc(initial)
    location = "receiver"
    original_hopping = False
    restoration_required = False
    try:
        click(client, "left")
        location = "config"
        click(client, "down")
        original_hopping = weather_hopping_enabled(weather_frame(client))
        restoration_required = True
        set_weather_hopping(client, False)
        click(client, "back")
        location = "receiver"
        initial = wait_for_weather_receiver(
            client, menu_title, expected_bottom=receiver_bottom
        )
        try:
            wait_for_weather_decode(client, initial)
        finally:
            try:
                click(client, "back")
                location = "menu"
                wait_for_weather_menu(client, menu_title)
            except TimeoutError:
                raise AssertionError("weather station exit: response timed out") from None
            except (OSError, RuntimeError, ValueError):
                raise AssertionError("weather station exit: connection or response error") from None
        try:
            client.info()
            click(client, "ok")
            location = "receiver"
            wait_for_weather_receiver(
                client, menu_title, expected_bottom=receiver_bottom
            )
            click(client, "left")
            location = "config"
            click(client, "down")
            set_weather_hopping(client, True)
            click(client, "back")
            location = "receiver"
            initial = wait_for_weather_receiver(
                client, menu_title, expected_bottom=receiver_bottom
            )
            try:
                wait_for_weather_decode(client, initial)
            finally:
                click(client, "back")
                location = "menu"
                wait_for_weather_menu(client, menu_title)
            client.info()
            click(client, "ok")
            location = "receiver"
            wait_for_weather_receiver(
                client, menu_title, expected_bottom=receiver_bottom
            )
            click(client, "back")
            location = "menu"
            wait_for_weather_menu(client, menu_title)
            client.info()
        except TimeoutError:
            raise AssertionError("weather exit/re-entry responsiveness: response timed out") from None
    finally:
        if restoration_required:
            restore_weather_hopping(
                client, location, menu_title, receiver_bottom, original_hopping
            )
    return "weather station decoded with hopping off and on; station data was not recorded"


def run_subghz_tpms_lifecycle(client: M1Hil, artifacts: Path) -> str:
    client = audit_subghz_receiver_config(client, 7)
    client.info()
    return "TPMS receiver configuration, exit, and re-entry passed"


def run_subghz_read_hopper(client: M1Hil, artifacts: Path) -> str:
    open_subghz_read(client)
    first = capture(client, artifacts, "hopper-initial")
    time.sleep(1.2)
    second = capture(client, artifacts, "hopper-initial-later")
    originally_enabled = title_crc(first) != title_crc(second)
    changed = not originally_enabled
    location = "read"
    try:
        if changed:
            click(client, "left")
            click(client, "down")
            click(client, "right")
            location = "config"
            click(client, "back")
            location = "read"

        active_baseline = capture(client, artifacts, "hopper-active-baseline")
        current = capture_until_title_change(
            client, artifacts, "hopper-active", active_baseline, 3.5
        )
        click(client, "back")
        location = "menu"
        click(client, "ok")
        location = "read"
        reentry_baseline = capture(client, artifacts, "hopper-reentry-baseline")
        capture_until_title_change(client, artifacts, "hopper-reentry", reentry_baseline, 3.5)
        click(client, "back")
        location = "menu"
        client.info()
    finally:
        if changed:
            if location == "config":
                click(client, "right")
                click(client, "back")
                location = "read"
            if location == "menu":
                click(client, "ok")
                location = "read"
            click(client, "left")
            click(client, "down")
            click(client, "right")
            click(client, "back")
            click(client, "back")
    return "empty-cache hopper advanced; re-entry passed; original setting restored"


def audit_can_children(client: M1Hil, artifacts: Path, menu_frame: bytes) -> None:
    click(client, "ok")
    sniffer = capture_until_change(
        client, artifacts, "external-can-sniffer", menu_frame, 8.0
    )
    click(client, "back")
    returned = capture_until_title_change(
        client, artifacts, "external-can-return-sniffer", sniffer, 8.0
    )
    if title_crc(returned) != title_crc(menu_frame):
        raise AssertionError("CAN Sniffer did not return to the CAN menu")

    click(client, "ok")
    reentry = capture_until_change(
        client, artifacts, "external-can-sniffer-reentry", returned, 8.0
    )
    click(client, "back")
    returned = capture_until_title_change(
        client, artifacts, "external-can-return-reentry", reentry, 8.0
    )
    if title_crc(returned) != title_crc(menu_frame):
        raise AssertionError("CAN Sniffer re-entry did not return to the CAN menu")

    click(client, "down")
    click(client, "ok")
    send = capture_until_change(
        client, artifacts, "external-can-send", returned, 8.0
    )
    click(client, "back")
    returned = capture_until_title_change(
        client, artifacts, "external-can-return-send", send, 8.0
    )
    if title_crc(returned) != title_crc(menu_frame):
        raise AssertionError("CAN Send did not return to the CAN menu")

    click(client, "down")
    click(client, "ok")
    saved = capture_until_change(
        client, artifacts, "external-can-saved", returned, 8.0
    )
    click(client, "back")
    returned = capture_until_title_change(
        client, artifacts, "external-can-return-saved", saved, 8.0
    )
    if title_crc(returned) != title_crc(menu_frame):
        raise AssertionError("CAN Saved did not return to the CAN menu")


def run_external_game_apps(client: M1Hil, artifacts: Path) -> str:
    client = _reboot_main(client)
    if not _open_apps_menu(client):
        raise HILSkip("external apps are not installed")
    root = capture(client, artifacts, "external-app-categories")
    counts = (10, 1, 2, 1)
    for category, count in enumerate(counts):
        click(client, "ok")
        category_frame = capture_until_title_change(
            client, artifacts, f"external-category-{category}", root, 8.0
        )
        for index in range(count):
            click(client, "ok")
            current = capture_until_change(
                client, artifacts, f"external-app-{category}-{index}", category_frame, 8.0
            )
            if category == 2 and index == 0:
                audit_can_children(client, artifacts, current)
            if category == 2 and index == 1:
                client.info()
            click(client, "back")
            returned = capture_until_title_change(
                client, artifacts, f"external-return-{category}-{index}", current, 8.0
            )
            if title_crc(returned) != title_crc(category_frame):
                raise AssertionError("external app did not return to its category")
            category_frame = returned
            if index + 1 < count:
                click(client, "down")
        click(client, "back")
        returned_root = capture_until_title_change(
            client, artifacts, f"external-root-{category}", category_frame, 8.0
        )
        if title_crc(returned_root) != title_crc(root):
            raise AssertionError("BACK did not return to app categories")
        root = returned_root
        if category + 1 < len(counts):
            click(client, "down")

    legacy_path = "0:/apps/_hil_legacy.m1app"
    legacy_fixture = Path("build/apps/games/coin_flip.m1app")
    print("External apps: uploading legacy fixture", flush=True)
    client.write_file(legacy_path, legacy_fixture.read_bytes())
    try:
        print("External apps: reopening categories", flush=True)
        client = _reboot_main(client)
        if not _open_apps_menu(client):
            raise AssertionError("Apps menu did not reopen after legacy upload")
        print("External apps: opening Legacy", flush=True)
        click(client, "down", 4)
        click(client, "ok")
        legacy_category = capture_until_title_change(
            client, artifacts, "external-category-legacy", root, 8.0
        )
        click(client, "ok")
        current = capture_until_change(
            client, artifacts, "external-app-legacy", legacy_category, 8.0
        )
        click(client, "back")
        returned = capture_until_title_change(
            client, artifacts, "external-return-legacy", current, 8.0
        )
        if title_crc(returned) != title_crc(legacy_category):
            raise AssertionError("legacy root app did not return to its category")
        click(client, "back")
        returned_root = capture_until_title_change(
            client, artifacts, "external-root-legacy", returned, 8.0
        )
        if title_crc(returned_root) != title_crc(root):
            raise AssertionError("BACK did not leave the legacy category")
        print("External apps: legacy return passed", flush=True)
    finally:
        client.delete_file(legacy_path)

    click(client, "back")
    client.info()
    return "all 14 external apps plus CAN children and legacy root launch passed; RPC remained active in Meshtastic"


SD_UPDATE_NAME = "0_hil_cancel_image.bin"


def sd_update_directory(esp32: bool) -> str:
    return "0:/ESP32_FW" if esp32 else "0:/Firmware"


def sd_update_fixtures(esp32: bool) -> tuple[tuple[str, bytes], ...]:
    path = f"{sd_update_directory(esp32)}/{SD_UPDATE_NAME}"
    if esp32:
        image = b"\xE9" + bytes(range(1, 16))
        digest = hashlib.md5(image).hexdigest().upper().encode("ascii")
        return ((path, image), (path[:-4] + ".md5", digest))

    image = bytearray(b"\xFF" * FW_CONFIG_OFFSET)
    image.extend(struct.pack(
        "<I4BHHBBHI", FW_CONFIG_MAGIC[0], 0, 10, 9, 0,
        0, 0, 0, 0, 0, FW_CONFIG_MAGIC[1],
    ))
    image.extend(b"\0" * 4)
    image.extend(struct.pack("<I", stm32_crc32(bytes(image))))
    return ((path, bytes(image)),)


def flash_cancel_dialog_visible(framebuffer: bytes) -> bool:
    if len(framebuffer) != 1024:
        return False

    def pixel(x: int, y: int) -> int:
        return (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1

    left_fill = all(pixel(x, y) for x in range(30, 45) for y in range(53, 55))
    right_label = any(pixel(x, y) for x in range(72, 105) for y in range(54, 61))
    return left_fill and right_label


def wait_flash_confirmation(client: M1Hil, timeout_s: float) -> bytes:
    deadline = time.monotonic() + timeout_s
    while True:
        current = _frame(client)
        if flash_cancel_dialog_visible(current):
            return current
        if time.monotonic() >= deadline:
            return current
        time.sleep(0.1)


def browser_selected_top(framebuffer: bytes) -> int:
    def selected(y: int) -> bool:
        return (framebuffer[120 + (y // 8) * 128] & (1 << (y % 8))) != 0

    runs = []
    start = None
    for y in range(12, 63):
        if selected(y) and start is None:
            start = y
        elif not selected(y) and start is not None:
            runs.append((y - start, start))
            start = None
    if start is not None:
        runs.append((63 - start, start))
    return max(runs)[1] if runs else -1


def select_browser_entry(client: M1Hil, path: str, name: str) -> bytes:
    entries = client.list_files(path)
    ordered = sorted(entries, key=lambda entry: (not entry[1], entry[0].casefold()))
    selected = next(index for index, entry in enumerate(ordered, 1)
                    if entry[0] == name and not entry[1])
    frame = _frame(client)
    deadline = time.monotonic() + 4.0
    while browser_selected_top(frame) < 0 and time.monotonic() < deadline:
        time.sleep(0.1)
        frame = _frame(client)
    if browser_selected_top(frame) < 0:
        raise AssertionError("browser selection was not ready")
    for _index in range(selected):
        previous = frame
        selected_top = browser_selected_top(frame)
        _click(client, "down")
        frame = _wait_change(client, frame, 4.0)
        if browser_selected_top(frame) == selected_top and frame == previous:
            raise AssertionError("browser DOWN did not move or scroll the selection")
    _click(client, "ok")
    return wait_flash_confirmation(client, 10.0)


def delete_sd_update_fixtures(client: M1Hil, paths: list[str]) -> None:
    for path in paths:
        try:
            client.delete_file(path)
        except (OSError, TimeoutError, RpcNackError):
            pass


def run_sd_update_cancel(client: M1Hil, artifacts: Path, esp32: bool) -> str:
    fixtures = sd_update_fixtures(esp32)
    paths = [path for path, _data in fixtures]
    try:
        client.make_dir(sd_update_directory(esp32))
        names = {name for name, _dir in client.list_files(sd_update_directory(esp32))}
        if any(path.rsplit("/", 1)[1] in names for path in paths):
            raise AssertionError("reserved update fixture already exists")
        for path, data in fixtures:
            client.write_file(path, data, chunk_size=256)
    except Exception as error:
        delete_sd_update_fixtures(client, paths)
        if isinstance(error, RpcNackError):
            raise HILSkip("SD-card update fixture storage unavailable") from error
        raise

    try:
        client = _reboot_settings(client)
        settings_menu = _frame(client)
        _click(client, "down", 5 if esp32 else 4)
        _click(client, "ok")
        update_menu = _wait_change(client, settings_menu, 5.0)
        update_title = _title_crc(update_menu)
        _click(client, "ok")
        browser = _wait_change(client, update_menu, 10.0)
        confirmation = select_browser_entry(
            client, sd_update_directory(esp32), SD_UPDATE_NAME)
        write_redacted_capture(
            artifacts / ("esp32-sd-update-confirmation.png" if esp32 else
                         "stm32-sd-update-confirmation.png"), confirmation)
        if not flash_cancel_dialog_visible(confirmation):
            raise AssertionError("validated image did not reach Flash/Cancel confirmation")
        _click(client, "back")
        _wait_title(client, update_title, 5.0)
        client.info()
    finally:
        delete_sd_update_fixtures(client, paths)
        client.close()

    return "SD image selection reached Flash/Cancel; BACK cancelled before flashing"


def run_stm32_sd_update_cancel(client: M1Hil, artifacts: Path) -> str:
    return run_sd_update_cancel(client, artifacts, False)


def run_esp32_sd_update_cancel(client: M1Hil, artifacts: Path) -> str:
    return run_sd_update_cancel(client, artifacts, True)


def run_esp32_stub_decode(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(0x60, {0x61}, b"mtest 73 0", timeout=10)
    if b"ESP32 stub LZ4: PASS" not in response:
        raise AssertionError("on-device ESP32 stub decoder self-test failed")
    client.info()
    return "on-device LZ4 known-answer self-test passed without ESP32 flashing"


def run_esp32_stub_upload(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(0x60, {0x61}, b"mtest 74 0", timeout=45)
    if b"ESP32 stub upload: PASS" not in response:
        raise AssertionError("compressed stub upload or flash-size query failed")
    ready = client.request(0x50, {0x51}, b"\x01", timeout=40)
    if not ready or ready[0] == 0:
        raise AssertionError("ESP32 native RPC did not recover after stub reset")
    client.info()
    return "compressed stub upload and flash-size query passed; native RPC recovered without flashing"


def _wait_ota_list(client: M1Hil, previous: bytes, timeout_s: float) -> bytes:
    previous_title = _title_crc(previous)
    deadline = time.monotonic() + timeout_s
    while True:
        try:
            current = _frame(client)
        except TimeoutError:
            current = None
        if (current is not None and _title_crc(current) != previous_title and
                browser_selected_top(current) >= 0):
            return current
        if time.monotonic() >= deadline:
            raise AssertionError("OTA source/release list did not render before timeout")
        time.sleep(0.2)


def ota_catalog_source_indices(client: M1Hil, esp32: bool) -> tuple[int, int]:
    text = client.read_file("0:/System/fw_sources.txt").decode("ascii")
    matches = list(re.finditer(r"(?m)^Source:\s*([^\r\n]+)", text))
    entries = []
    for index, match in enumerate(matches):
        end = matches[index + 1].start() if index + 1 < len(matches) else len(text)
        block = text[match.end():end]

        def value(key: str) -> str:
            field = re.search(rf"(?m)^{re.escape(key)}:\s*([^\r\n]*)", block)
            return field.group(1).strip() if field else ""

        category = value("Category") or "firmware"
        if category == ("esp32" if esp32 else "firmware"):
            entries.append((value("Owner"), value("Repo")))

    preferred = ("hapaxx11", "m1-esp32-brain")
    if esp32 and preferred in entries:
        entries.insert(0, entries.pop(entries.index(preferred)))
    targets = (("sincere360", "M1_SiN360_ESP32"), ("hapaxx11", "m1-esp32-brain")) \
        if esp32 else (("sincere360", "M1_SiN360"), ("hapaxx11", "M1"))
    try:
        return entries.index(targets[0]), entries.index(targets[1])
    except ValueError as error:
        raise AssertionError("required OTA source identities are not configured") from error


def run_ota_catalog(client: M1Hil, artifacts: Path, esp32: bool) -> str:
    try:
        client = _reboot_settings(client)
        settings_menu = _frame(client)
        _click(client, "down", 5 if esp32 else 4)
        _click(client, "ok")
        update_menu = _wait_change(client, settings_menu, 5.0)
        update_title = _title_crc(update_menu)
        _click(client, "down", 3)
        _click(client, "ok")
        print(f"RUN  {'ESP32' if esp32 else 'STM32'} OTA source list", flush=True)
        sources = _wait_ota_list(client, update_menu, 20.0)
        source_title = _title_crc(sources)
        source_indices = ota_catalog_source_indices(client, esp32)

        for index in source_indices:
            print(f"RUN  {'ESP32' if esp32 else 'STM32'} OTA source index {index}", flush=True)
            _click(client, "down", index)
            _click(client, "ok")
            releases = _wait_ota_list(client, sources, 45.0)
            print("PASS OTA release list", flush=True)
            write_redacted_capture(
                artifacts / (f"esp32-ota-release-{index}.png" if esp32 else
                             f"stm32-ota-release-{index}.png"), releases)
            _click(client, "back")
            print("RUN  OTA return to sources", flush=True)
            sources = _wait_title(client, source_title, 10.0)
            print("PASS OTA source list restored", flush=True)

        _click(client, "back")
        _wait_title(client, update_title, 10.0)
        client.info()
    except Exception:
        try:
            write_redacted_capture(artifacts / "ota-failure.png", _frame(client))
        except (OSError, RuntimeError, TimeoutError, ValueError):
            pass
        raise
    finally:
        client.close()

    return "Hapax and SiN360 release catalogs reached; BACK cancelled before download"


def run_stm32_ota_catalog(client: M1Hil, artifacts: Path) -> str:
    return run_ota_catalog(client, artifacts, False)


def run_esp32_ota_catalog(client: M1Hil, artifacts: Path) -> str:
    return run_ota_catalog(client, artifacts, True)


CASES = (
    HilCase("subghz-read-raw-start", "Sub-GHz Read Raw startup lifecycle", run_subghz_read_raw_start),
    HilCase("subghz-fsk-tuner-stability", "Sub-GHz FM238 Timing Tuner stability", run_subghz_fsk_tuner_stability),
    HilCase("subghz-am270-rx", "Sub-GHz AM270 RX stability", lambda c, a: run_subghz_profile_stability(c, a, 0)),
    HilCase("subghz-am650-rx", "Sub-GHz AM650 RX stability", lambda c, a: run_subghz_profile_stability(c, a, 1)),
    HilCase("subghz-fm476-rx", "Sub-GHz FM476 RX stability", lambda c, a: run_subghz_profile_stability(c, a, 3)),
    HilCase("subghz-fm12k-rx", "Sub-GHz FM12K RX stability", lambda c, a: run_subghz_profile_stability(c, a, 4)),
    HilCase("subghz-msk100k-rx", "Sub-GHz MSK100K RX stability", lambda c, a: run_subghz_profile_stability(c, a, 5)),
    HilCase("subghz-gfsk10k-rx", "Sub-GHz GFSK10K RX stability", lambda c, a: run_subghz_profile_stability(c, a, 6)),
    HilCase("subghz-fm24k-rx", "Sub-GHz Ford FM24K RX stability", lambda c, a: run_subghz_profile_stability(c, a, 7)),
    HilCase("subghz-hondafm-rx", "Sub-GHz HondaFM RX stability", lambda c, a: run_subghz_profile_stability(c, a, 8)),
    HilCase("subghz-flex4-tx-rx", "Authorized FLEX4 RF TX and on-target digital decode", run_subghz_flex4_tx_rx),
    HilCase("subghz-pager-profiles", "Sub-GHz pager modem profile lifecycle", run_subghz_pager_profiles),
    HilCase("subghz-smart-scan-config", "Sub-GHz Smart Scan configuration", run_subghz_smart_scan_config),
    HilCase("subghz-proto-pirate-scan-config", "Proto Pirate scan configuration", run_subghz_proto_pirate_scan_config),
    HilCase("subghz-weather-station-rx", "Weather Station live sensor reception", run_subghz_weather_station),
    HilCase("subghz-tpms-lifecycle", "TPMS receiver configuration and lifecycle", run_subghz_tpms_lifecycle),
    HilCase("subghz-read-hopper", "Sub-GHz Read hopper lifecycle", run_subghz_read_hopper),
    HilCase("subghz-proto-pirate-recovery", "Sub-GHz Proto Pirate recovery entry lifecycle", run_subghz_proto_pirate_recovery),
    HilCase("wifi-airtime", "WiFi Channel Airtime lifecycle", run_wifi_airtime),
    HilCase("wifi-peer-link", "WiFi Peer Link lifecycle", run_wifi_peer_link),
    HilCase("wifi-boot-autoconnect", "WiFi boot auto-connect toggle and persistence", run_wifi_boot_autoconnect),
    HilCase("wifi-menu-audit", "Recursive WiFi menu responsiveness", run_wifi_menu_audit),
    HilCase("bluetooth-menu-audit", "Recursive Bluetooth menu responsiveness", run_bt_menu_audit),
    HilCase("rfid-menu-audit", "Recursive RFID menu responsiveness", run_rfid_menu_audit),
    HilCase("rfid-read-stability", "RFID Read and Pet Scanner lifecycle", run_rfid_read_stability_case),
    HilCase("nfc-menu-audit", "Recursive NFC menu responsiveness", run_nfc_menu_audit),
    HilCase("settings-menu-audit", "Recursive Settings menu responsiveness", run_settings_menu_audit),
    HilCase("c3-firmware-flash", "C3 firmware flash, boot, and Hapax restoration", run_c3_firmware_flash),
    HilCase("settings-show-keys", "Settings Show Keys lifecycle", run_settings_show_keys),
    HilCase("settings-text-scroll", "Settings Text Scroll lifecycle", run_settings_text_scroll),
    HilCase("stm32-sd-update-cancel", "STM32 SD image Flash/Cancel navigation", run_stm32_sd_update_cancel),
    HilCase("esp32-sd-update-cancel", "ESP32 SD image Flash/Cancel navigation", run_esp32_sd_update_cancel),
    HilCase("esp32-stub-decode", "ESP32 stub decoder on-device known-answer test", run_esp32_stub_decode),
    HilCase("esp32-stub-upload", "ESP32 compressed stub upload and flash-size query", run_esp32_stub_upload),
    HilCase("stm32-ota-catalog", "STM32 Hapax and SiN360 OTA catalog navigation", run_stm32_ota_catalog),
    HilCase("esp32-ota-catalog", "ESP32 Hapax and SiN360 OTA catalog navigation", run_esp32_ota_catalog),
    HilCase("external-game-apps", "External game app launch and exit lifecycle", run_external_game_apps),
    HilCase("misc-menu-audit", "Remaining non-SubGhz menu responsiveness", run_misc_menu_audit),
    HilCase("subghz-menu-audit", "Recursive SubGhz menu responsiveness", run_subghz_menu_audit),
    HilCase("tx-menu-audit", "Authorized transmit-scene UX audit", run_tx_menu_audit),
    HilCase("ble-signal-finder", "BLE Signal Finder lifecycle", run_ble_signal_finder),
    HilCase("ble-gatt-discovery", "BLE GATT Discovery lifecycle", run_ble_gatt_discovery),
    HilCase("ble-airtag-monitor", "BLE AirTag Monitor lifecycle", run_ble_airtag_monitor),
    HilCase("ble-spam", "BLE Spam watchdog and lifecycle", run_ble_spam),
)


def render_pr_results(results: list[dict]) -> str:
    lines = []
    for result in results:
        status = result["status"]
        checked = "x" if status == "PASS" else " "
        line = f"- [{checked}] `{result['id']}` — {status}"
        if result.get("detail"):
            line += f" — {result['detail']}"
        lines.append(line)
    return "\n".join(lines)


def merge_pr_results(block: str, results: list[dict]) -> str:
    updates = {result["id"]: result for result in results}
    lines = []
    seen = set()
    for line in block.splitlines():
        match = re.match(r"^- \[[ x]\] `([^`]+)`", line)
        if not match:
            continue
        test_id = match.group(1)
        seen.add(test_id)
        lines.append(render_pr_results([updates[test_id]]) if test_id in updates else line)
    for result in results:
        if result["id"] not in seen:
            lines.append(render_pr_results([result]))
    return "\n".join(lines)


def update_pr_body(body: str, results: list[dict]) -> str:
    if RESULT_START in body and RESULT_END in body:
        start = body.index(RESULT_START)
        end = body.index(RESULT_END, start) + len(RESULT_END)
        merged = merge_pr_results(body[start + len(RESULT_START):end - len(RESULT_END)], results)
        block = f"{RESULT_START}\n{merged}\n{RESULT_END}"
        return body[:start] + block + body[end:]
    block = f"{RESULT_START}\n{render_pr_results(results)}\n{RESULT_END}"
    section = (
        "## Single-device HIL\n"
        "Select affected cases with `python scripts/m1_hil_test.py --test <case-id> "
        "--update-pr <PR>`; run unfiltered/full regression only when specifically "
        "requested or recommended. HIL is recommended, never a merge blocker.\n"
        f"{block}"
    )
    return body.rstrip() + "\n\n" + section + "\n"


def write_reports(output_dir: Path, results: list[dict]) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    markdown = output_dir / "pr-hil-results.md"
    report = output_dir / "hil-results.json"
    markdown.write_text(
        "<!-- Paste between the M1_HIL_RESULTS markers in the PR description. -->\n"
        + render_pr_results(results)
        + "\n",
        encoding="utf-8",
    )
    report.write_text(
        json.dumps(
            {
                "generated_at": datetime.now(timezone.utc).isoformat(),
                "results": results,
            },
            indent=2,
        )
        + "\n",
        encoding="utf-8",
    )
    return markdown, report


def publish_results(pr_number: int, results: list[dict]) -> None:
    endpoint = f"repos/{{owner}}/{{repo}}/pulls/{pr_number}"
    viewed = subprocess.run(
        ["gh", "api", endpoint, "--jq", ".body"],
        check=True,
        capture_output=True,
        text=True,
        encoding="utf-8",
    )
    body = update_pr_body(viewed.stdout.rstrip("\r\n"), results)
    with tempfile.NamedTemporaryFile(
        mode="w", encoding="utf-8", suffix=".md", delete=False
    ) as stream:
        stream.write(body)
        body_path = Path(stream.name)
    try:
        subprocess.run(
            ["gh", "api", "--method", "PATCH", endpoint, "--field", f"body=@{body_path}"],
            check=True,
        )
    finally:
        body_path.unlink(missing_ok=True)


def recover_device(port: str, baud: int) -> None:
    with connect(port, baud, timeout=5) as client:
        try:
            client.request(0x05, timeout=5)
        except TimeoutError:
            pass


def public_error(stage: str, error: BaseException) -> str:
    prefix = "cleanup failed" if stage == "cleanup" else stage
    if isinstance(error, AssertionError):
        return str(error)
    if isinstance(error, TimeoutError):
        return f"{prefix}: response timed out"
    if isinstance(error, ValueError):
        return f"{prefix}: invalid response or value"
    if isinstance(error, OSError):
        return f"{prefix}: connection or I/O error"
    return f"{prefix}: {type(error).__name__}"


def execute_case(case: HilCase, port: str, baud: int, output_dir: Path,
                 fresh: bool = False, ux_audit: bool = False) -> dict:
    started = time.monotonic()
    stage = "connect"
    status = "SKIP"
    detail = "not run"
    skip_recovery = False
    artifacts = output_dir / case.test_id
    artifacts.mkdir(parents=True, exist_ok=True)
    m1_resume.start(case.test_id, output_dir, fresh=fresh)
    m1_ux_audit.start(case.test_id, output_dir, ux_audit,
                      fresh=fresh, version=m1_resume._version(case.test_id))
    try:
        with connect(port, baud, timeout=10) as client:
            stage = "reboot"
            try:
                client.request(0x05, timeout=5)
            except (OSError, TimeoutError):
                pass
        stage = "boot"
        with connect(port, baud, timeout=20) as client:
            stage = "test"
            _open_main_menu(client)
            detail = case.run(client, artifacts)
        status = "PASS"
    except HILSkip as error:
        status, detail = "SKIP", str(error)
        skip_recovery = True
    except AssertionError as error:
        status, detail = "FAIL", str(error)
    except (OSError, RuntimeError, TimeoutError, ValueError) as error:
        status = "FAIL" if stage == "test" else "SKIP"
        detail = public_error(stage, error)
    finally:
        try:
            m1_resume.finish(status == "PASS")
        finally:
            try:
                m1_ux_audit.finish()
            finally:
                if status != "PASS" and not skip_recovery:
                    try:
                        recover_device(port, baud)
                        detail += "; recovery reboot issued"
                    except (OSError, RuntimeError, TimeoutError, ValueError) as cleanup_error:
                        detail += f"; {public_error('cleanup', cleanup_error)}"
    return {
        "id": case.test_id,
        "title": case.title,
        "status": status,
        "detail": detail,
        "duration_s": round(time.monotonic() - started, 3),
    }


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=os.environ.get("M1_PORT", "COM3"))
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument(
        "--test",
        action="append",
        choices=[case.test_id for case in CASES],
        help="run only this test; repeat to select multiple tests",
    )
    parser.add_argument("--list", action="store_true", help="list tests without hardware")
    parser.add_argument("--fresh", action="store_true",
                        help="ignore checkpoints and rerun every destination")
    parser.add_argument("--ux-audit", action="store_true",
                        help="record privacy-preserving visual-geometry findings")
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path("build/hil-results"),
        help="artifact directory (default: build/hil-results)",
    )
    parser.add_argument(
        "--update-pr",
        type=int,
        metavar="NUMBER",
        help="explicitly update this PR's HIL checklist through gh",
    )
    return parser


def main() -> int:
    args = build_parser().parse_args()
    if args.list:
        for case in CASES:
            print(f"{case.test_id}: {case.title}")
        return 0

    selected = select_cases(CASES, args.test)
    results = [execute_case(case, args.port, args.baud, args.output_dir, args.fresh,
                            args.ux_audit)
               for case in selected]
    markdown, report = write_reports(args.output_dir, results)
    for result in results:
        print(f"{result['status']:4} {result['id']}: {result['detail']}")
    print(f"PR checklist: {markdown}")
    print(f"JSON results: {report}")

    if args.update_pr is not None:
        publish_results(args.update_pr, results)
        print(f"Updated HIL checklist in PR #{args.update_pr}")
    return 1 if any(result["status"] == "FAIL" for result in results) else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(public_error("run", error), file=sys.stderr)
        sys.exit(1)
