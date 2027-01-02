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
import threading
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
from m1_nfc_menu_audit import run_read_cancel_stability as run_nfc_read_stability
from m1_nfc_menu_audit import run_ndef_key_editor as run_nfc_ndef_key_editor
from m1_misc_menu_audit import run_ir_custom_move, run_ir_debug_rx, run_ir_learn_cancel
from m1_nfc_menu_audit import run_ulc_key_store as run_nfc_ulc_key_store
from m1_nfc_menu_audit import run_mfc_key_store as run_nfc_mfc_key_store
from m1_nfc_menu_audit import run_desfire_info as run_nfc_desfire_info
from m1_nfc_menu_audit import run_desfire_key_editor as run_nfc_desfire_key_editor
from m1_nfc_menu_audit import run_desfire_read_cancel as run_nfc_desfire_read_cancel
from m1_nfc_menu_audit import run_xiaomi_auth_cancel as run_nfc_xiaomi_auth_cancel
from m1_nfc_menu_audit import run_type4_read_cancel as run_nfc_type4_read_cancel
from m1_nfc_menu_audit import run_emv_read_cancel as run_nfc_emv_read_cancel
from m1_nfc_menu_audit import run_ntag4xx_read_cancel as run_nfc_ntag4xx_read_cancel
from m1_nfc_menu_audit import run_felica_read_cancel as run_nfc_felica_read_cancel
from m1_nfc_menu_audit import run_st25tb_read_cancel as run_nfc_st25tb_read_cancel
from m1_nfc_menu_audit import run_slix_read_cancel as run_nfc_slix_read_cancel
from m1_nfc_menu_audit import run_mfc_plus_read_cancel as run_nfc_mfc_plus_read_cancel
from m1_nfc_menu_audit import run_nfcv_read_cancel as run_nfc_nfcv_read_cancel
from m1_nfc_menu_audit import run_3a_read_cancel as run_nfc_3a_read_cancel
from m1_nfc_menu_audit import run_3b_read_cancel as run_nfc_3b_read_cancel
from m1_nfc_menu_audit import run_4a_read_cancel as run_nfc_4a_read_cancel
from m1_nfc_menu_audit import run_4b_read_cancel as run_nfc_4b_read_cancel
from m1_nfc_menu_audit import run_ntag4xx_info as run_nfc_ntag4xx_info
from m1_nfc_menu_audit import run_st25tb_info as run_nfc_st25tb_info
from m1_nfc_menu_audit import run_slix_info as run_nfc_slix_info
from m1_nfc_menu_audit import run_mfc_plus_info as run_nfc_mfc_plus_info
from m1_nfc_menu_audit import run_mfc_plus_ats_info as run_nfc_mfc_plus_ats_info
from m1_nfc_menu_audit import run_mfc_plus_ev_info as run_nfc_mfc_plus_ev_info
from m1_nfc_menu_audit import run_t4t_ndef_info as run_nfc_t4t_ndef_info
from m1_nfc_menu_audit import run_nfcb_info as run_nfc_nfcb_info
from m1_nfc_menu_audit import run_emv_info as run_nfc_emv_info
from m1_nfc_menu_audit import run_trt_info as run_nfc_trt_info
from m1_nfc_menu_audit import run_mykey_info as run_nfc_mykey_info
from m1_nfc_menu_audit import run_csc_info as run_nfc_csc_info
from m1_nfc_menu_audit import run_hworld_info as run_nfc_hworld_info
from m1_nfc_menu_audit import run_metromoney_info as run_nfc_metromoney_info
from m1_nfc_menu_audit import run_washcity_info as run_nfc_washcity_info
from m1_nfc_menu_audit import run_microel_info as run_nfc_microel_info
from m1_nfc_menu_audit import run_mizip_info as run_nfc_mizip_info
from m1_nfc_menu_audit import run_hi_info as run_nfc_hi_info
from m1_nfc_menu_audit import run_hid_info as run_nfc_hid_info
from m1_nfc_menu_audit import run_aime_info as run_nfc_aime_info
from m1_nfc_menu_audit import run_two_cities_info as run_nfc_two_cities_info
from m1_nfc_menu_audit import run_banapass_info as run_nfc_banapass_info
from m1_nfc_menu_audit import run_umarsh_info as run_nfc_umarsh_info
from m1_nfc_menu_audit import run_myki_info as run_nfc_myki_info
from m1_nfc_menu_audit import run_itso_info as run_nfc_itso_info
from m1_nfc_menu_audit import run_opal_info as run_nfc_opal_info
from m1_nfc_menu_audit import run_all_in_one_info as run_nfc_all_in_one_info
from m1_nfc_menu_audit import run_smartrider_info as run_nfc_smartrider_info
from m1_nfc_menu_audit import run_bip_info as run_nfc_bip_info
from m1_nfc_menu_audit import run_charliecard_info as run_nfc_charliecard_info
from m1_nfc_menu_audit import run_kazan_info as run_nfc_kazan_info
from m1_nfc_menu_audit import run_gallagher_info as run_nfc_gallagher_info
from m1_nfc_menu_audit import run_zolotaya_info as run_nfc_zolotaya_info
from m1_nfc_menu_audit import run_zolotaya_online_info as run_nfc_zolotaya_online_info
from m1_nfc_menu_audit import run_skylanders_info as run_nfc_skylanders_info
from m1_nfc_menu_audit import run_disney_infinity_info as run_nfc_disney_infinity_info
from m1_nfc_menu_audit import run_saflok_info as run_nfc_saflok_info
from m1_nfc_menu_audit import run_saflok_ulc_info as run_nfc_saflok_ulc_info
from m1_nfc_menu_audit import run_clipper_info as run_nfc_clipper_info
from m1_nfc_menu_audit import run_plantain_info as run_nfc_plantain_info
from m1_nfc_menu_audit import run_ventra_info as run_nfc_ventra_info
from m1_nfc_menu_audit import run_troika_info as run_nfc_troika_info
from m1_nfc_menu_audit import run_social_moscow_info as run_nfc_social_moscow_info
from m1_nfc_menu_audit import run_szppk_info as run_nfc_szppk_info
from m1_nfc_menu_audit import run_mfc_restore_cancel as run_nfc_mfc_restore_cancel
from m1_nfc_menu_audit import run_st25tb_restore_cancel as run_nfc_st25tb_restore_cancel
from m1_nfc_menu_audit import run_nfcv_restore_cancel as run_nfc_nfcv_restore_cancel
from m1_nfc_menu_audit import run_felica_restore_cancel as run_nfc_felica_restore_cancel
from m1_nfc_menu_audit import run_felica_emulate_cancel as run_nfc_felica_emulate_cancel
from m1_nfc_menu_audit import run_aic_info as run_nfc_aic_info
from m1_rfid_menu_audit import run as run_rfid_menu_tree
from m1_rfid_menu_audit import run_read_stability
from m1_rfid_menu_audit import (
    run_raw_ask_capture, run_raw_psk_capture, run_raw_emulation, raw_emulation_fixture,
    run_write_password_cancel,
)
import m1_settings_menu_audit as settings_audit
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


def run_rfid_raw_ask_case(client: M1Hil, artifacts: Path) -> str:
    return run_raw_ask_capture(client)


def run_rfid_raw_psk_case(client: M1Hil, artifacts: Path) -> str:
    return run_raw_psk_capture(client)


def run_rfid_raw_emulation_case(client: M1Hil, artifacts: Path) -> str:
    return run_raw_emulation(client)


def run_rfid_write_password_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_write_password_cancel(client)


def run_nfc_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_menu_tree(client)


def run_nfc_read_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_read_stability(client)


def run_nfc_ndef_key_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_ndef_key_editor(client)


def run_nfc_ulc_key_store_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_ulc_key_store(client)


def run_nfc_mfc_key_store_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_key_store(client)


def run_nfc_desfire_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_desfire_info(client)


def run_nfc_desfire_key_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_desfire_key_editor(client)


def run_nfc_desfire_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_desfire_read_cancel(client)


def run_nfc_xiaomi_auth_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_xiaomi_auth_cancel(client)


def run_nfc_type4_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_type4_read_cancel(client)


def run_nfc_emv_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_emv_read_cancel(client)


def run_nfc_ntag4xx_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_ntag4xx_read_cancel(client)


def run_nfc_felica_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_felica_read_cancel(client)


def run_nfc_st25tb_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_st25tb_read_cancel(client)


def run_nfc_slix_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_slix_read_cancel(client)


def run_nfc_mfc_plus_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_plus_read_cancel(client)


def run_nfc_nfcv_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_nfcv_read_cancel(client)


def run_nfc_3a_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_3a_read_cancel(client)


def run_nfc_3b_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_3b_read_cancel(client)


def run_nfc_4a_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_4a_read_cancel(client)


def run_nfc_4b_read_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_4b_read_cancel(client)


def run_nfc_ntag4xx_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_ntag4xx_info(client)


def run_nfc_st25tb_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_st25tb_info(client)


def run_nfc_slix_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_slix_info(client)


def run_nfc_mfc_plus_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_plus_info(client)


def run_nfc_mfc_plus_ats_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_plus_ats_info(client)


def run_nfc_mfc_plus_ev_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_plus_ev_info(client)


def run_nfc_t4t_ndef_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_t4t_ndef_info(client)


def run_nfc_nfcb_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_nfcb_info(client)


def run_nfc_emv_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_emv_info(client)


def run_nfc_trt_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_trt_info(client)


def run_nfc_mykey_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mykey_info(client)


def run_nfc_csc_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_csc_info(client)


def run_nfc_hworld_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_hworld_info(client)


def run_nfc_metromoney_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_metromoney_info(client)


def run_nfc_washcity_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_washcity_info(client)


def run_nfc_microel_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_microel_info(client)


def run_nfc_mizip_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mizip_info(client)


def run_nfc_hi_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_hi_info(client)


def run_nfc_hid_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_hid_info(client)


def run_nfc_aime_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_aime_info(client)


def run_nfc_two_cities_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_two_cities_info(client)


def run_nfc_banapass_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_banapass_info(client)


def run_nfc_umarsh_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_umarsh_info(client)


def run_nfc_myki_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_myki_info(client)


def run_nfc_itso_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_itso_info(client)


def run_nfc_opal_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_opal_info(client)


def run_nfc_all_in_one_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_all_in_one_info(client)


def run_nfc_smartrider_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_smartrider_info(client)


def run_nfc_bip_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_bip_info(client)


def run_nfc_charliecard_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_charliecard_info(client)


def run_nfc_kazan_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_kazan_info(client)


def run_nfc_gallagher_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_gallagher_info(client)


def run_nfc_zolotaya_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_zolotaya_info(client)


def run_nfc_zolotaya_online_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_zolotaya_online_info(client)


def run_nfc_skylanders_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_skylanders_info(client)


def run_nfc_disney_infinity_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_disney_infinity_info(client)


def run_nfc_saflok_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_saflok_info(client)


def run_nfc_saflok_ulc_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_saflok_ulc_info(client)


def run_nfc_clipper_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_clipper_info(client)


def run_nfc_plantain_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_plantain_info(client)


def run_nfc_ventra_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_ventra_info(client)


def run_nfc_troika_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_troika_info(client)


def run_nfc_social_moscow_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_social_moscow_info(client)


def run_nfc_szppk_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_szppk_info(client)


def run_nfc_mfc_restore_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_mfc_restore_cancel(client)


def run_nfc_st25tb_restore_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_st25tb_restore_cancel(client)


def run_nfc_nfcv_restore_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_nfcv_restore_cancel(client)


def run_nfc_felica_restore_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_felica_restore_cancel(client)


def run_nfc_felica_emulate_cancel_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_felica_emulate_cancel(client)


def run_nfc_aic_info_case(client: M1Hil, artifacts: Path) -> str:
    return run_nfc_aic_info(client)


def run_settings_menu_audit(client: M1Hil, artifacts: Path) -> str:
    return run_settings_menu_tree(client)


def run_settings_show_keys(client: M1Hil, artifacts: Path) -> str:
    client = _reboot_settings(client)
    _audit_lcd_row(client, 12)
    return "Show Keys navigation, toggle, and restore passed"


def run_settings_power_reboot_visual(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    fresh = settings_audit._audit_power_reboot(client, open_main=False)
    try:
        fresh.info()
    finally:
        fresh.close()
    return "Reboot confirmation font region and subsequent RPC passed"


def run_settings_text_size(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    return settings_audit.run_text_size(client)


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
    "subghz-cli-carrier", "subghz-cli-chat", "c3-firmware-flash", "stm32-ota-catalog", "esp32-ota-catalog",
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


EXTERNAL_APP_MISSING_SYMBOL_FRAME_CRC = 0x472F1887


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
            if zlib.crc32(current) == EXTERNAL_APP_MISSING_SYMBOL_FRAME_CRC:
                raise AssertionError("external app reported a missing symbol")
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


MIDI_HIL_PATH = "0:/Music/_hil_midi.mid"
MIDI_HIL_NAME_CRC = 0x7709689A


def m1_app_manifest_name(data: bytes) -> str | None:
    if len(data) < 52 or data[:4] != b"\x7fELF" or data[4:6] != b"\x01\x01":
        return None
    try:
        header = struct.unpack_from("<16sHHIIIIIHHHHHH", data)
        section_offset = header[6]
        section_count = header[12]
        string_index = header[13]
        if section_count == 0 or string_index >= section_count:
            return None
        sections = [struct.unpack_from("<IIIIIIIIII", data, section_offset + i * 40)
                    for i in range(section_count)]
        string_section = sections[string_index]
        strings = data[string_section[4]:string_section[4] + string_section[5]]
        for section in sections:
            name_end = strings.find(b"\0", section[0])
            if name_end < 0 or strings[section[0]:name_end] != b".m1meta" or section[5] < 40:
                continue
            magic, _api, _stack = struct.unpack_from("<IHH", data, section[4])
            if magic != 0x4D314150:
                return None
            name = data[section[4] + 8:section[4] + 40].split(b"\0", 1)[0]
            return name.decode("ascii")
    except (IndexError, UnicodeError, ValueError, struct.error):
        return None
    return None


def m1_app_row_index(client: M1Hil, category: str, display_name: str) -> int | None:
    directory = f"0:/apps/{category}"
    names = []
    for filename, is_dir in client.list_files(directory)[:16]:
        if is_dir or not filename.endswith(".m1app"):
            continue
        data = client.read_file(f"{directory}/{filename}")
        names.append(m1_app_manifest_name(data) or filename[:-6])
    names.sort()
    try:
        return names.index(display_name)
    except ValueError:
        return None


def midi_fixture_name_crc(framebuffer: bytes) -> int:
    if len(framebuffer) != 1024:
        raise ValueError("expected a 1024-byte framebuffer")
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(16, 32) for x in range(128)
    )
    return zlib.crc32(region)


def midi_hil_fixture() -> bytes:
    return (
        b"MThd\x00\x00\x00\x06\x00\x00\x00\x01\x01\xE0"
        b"MTrk\x00\x00\x00\x0D"
        b"\x00\x90\x3C\x40"
        b"\xCB\x00\x80\x3C\x00"
        b"\x00\xFF\x2F\x00"
    )


def run_music_player_midi(client: M1Hil, artifacts: Path) -> str:
    client = _reboot_main(client)
    try:
        music_player_index = m1_app_row_index(client, "Media", "Music Player")
    except RpcNackError as error:
        raise HILSkip("Music Player app is not installed") from error
    if music_player_index is None:
        raise HILSkip("Music Player app is not installed")

    uploaded = False
    opened = False
    try:
        client.make_dir("0:/Music")
        client.write_file(MIDI_HIL_PATH, midi_hil_fixture(), exclusive=True)
        uploaded = True
        entries = client.list_files("0:/Music")[:256]
        playable = [
            name for name, is_dir in entries
            if not is_dir and name.lower().endswith((".fmf", ".mid", ".midi"))
        ]
        fixture_index = playable.index("_hil_midi.mid")

        if not _open_apps_menu(client):
            raise HILSkip("external apps are not installed")
        opened = True
        root = capture(client, artifacts, "music-midi-categories")
        click(client, "down")
        click(client, "ok")
        category = capture_until_title_change(
            client, artifacts, "music-midi-category", root, 8.0
        )
        click(client, "down", music_player_index)
        click(client, "ok")
        browser = capture_until_title_change(
            client, artifacts, "music-midi-browser", category, 8.0
        )
        click(client, "down", fixture_index)
        highlighted = capture(client, artifacts, "music-midi-highlighted")
        if midi_fixture_name_crc(highlighted) != MIDI_HIL_NAME_CRC:
            raise AssertionError("highlighted file is not the MIDI fixture")
        click(client, "ok")
        playing = capture_until_title_change(
            client, artifacts, "music-midi-playing", browser, 8.0
        )
        if zlib.crc32(playing) == EXTERNAL_APP_MISSING_SYMBOL_FRAME_CRC:
            raise AssertionError("Music Player reported a missing symbol")

        click(client, "ok")
        paused = capture_until_title_change(
            client, artifacts, "music-midi-paused", playing, 3.0
        )
        time.sleep(0.35)
        stable = capture(client, artifacts, "music-midi-pause-stable")
        if stable != paused:
            raise AssertionError("MIDI playback advanced while paused")

        click(client, "right")
        shifted = capture_until_change(
            client, artifacts, "music-midi-octave-up", paused, 3.0
        )
        if title_crc(shifted) != title_crc(paused):
            raise AssertionError("octave control changed the playback state")
        click(client, "left")
        restored = capture_until_change(
            client, artifacts, "music-midi-octave-restored", shifted, 3.0
        )
        if restored != paused:
            raise AssertionError("octave down did not restore the paused display")

        click(client, "ok")
        resumed = capture_until_title_change(
            client, artifacts, "music-midi-resumed", paused, 3.0
        )
        click(client, "back")
        returned = capture_until_title_change(
            client, artifacts, "music-midi-stopped", resumed, 3.0
        )
        if title_crc(returned) != title_crc(browser):
            raise AssertionError("BACK did not return to the music browser")
        click(client, "back")
        category_return = capture_until_title_change(
            client, artifacts, "music-midi-exited", returned, 3.0
        )
        if title_crc(category_return) != title_crc(category):
            raise AssertionError("BACK did not return to the Media category")
        client.info()
        return "MIDI selection, pause, octave transpose, resume, stop, exit, and cleanup passed"
    finally:
        try:
            if opened:
                click(client, "back", 3)
        finally:
            if uploaded:
                client.delete_file(MIDI_HIL_PATH)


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


def select_browser_item(client: M1Hil, path: str, name: str, is_dir: bool,
                        file_change: bool = False) -> bytes:
    entries = client.list_files(path)
    ordered = sorted(entries, key=lambda entry: (not entry[1], entry[0].casefold()))
    selected = next(index for index, entry in enumerate(ordered, 1)
                    if entry[0] == name and bool(entry[1]) == is_dir)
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
    if is_dir or file_change:
        return _wait_change(client, frame, 4.0)
    return wait_flash_confirmation(client, 10.0)


def enter_browser_directory(client: M1Hil, path: str, name: str) -> bytes:
    return select_browser_item(client, path, name, True)


def select_browser_entry(client: M1Hil, path: str, name: str) -> bytes:
    return select_browser_item(client, path, name, False)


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
        enter_browser_directory(
            client, "0:/", sd_update_directory(esp32).rsplit("/", 1)[1])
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


IR_RAW_FIXTURE = "0:/IR/Learned/_m1_hil_raw.ir"


def ir_raw_fixture() -> bytes:
    timings = " ".join(["4000"] * 512)
    return (
        "Filetype: IR signals file\nVersion: 1\n#\n"
        "name: RawTest\ntype: raw\nfrequency: 38000\n"
        f"duty_cycle: 0.330000\ndata: {timings}\n"
    ).encode("ascii")


def ir_nec_decode_fixture() -> bytes:
    address = 0x04
    command = 0x08
    bits = address | ((~address & 0xFF) << 8) | (command << 16) | ((~command & 0xFF) << 24)
    timings = [9000, 4500]
    for index in range(32):
        timings.extend((560, 1690 if (bits >> index) & 1 else 560))
    timings.append(560)
    return ("Filetype: IR signals file\nVersion: 1\n#\n"
            "name: SyntheticNEC\ntype: raw\nfrequency: 38000\nduty_cycle: 0.33\n"
            "data: " + " ".join(str(value) for value in timings) + "\n").encode("ascii")


def run_ir_cli_decode(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    input_path = "0:/IR/Learned/_hil_decode_in.ir"
    output_path = "0:/IR/Learned/_hil_decode_out.ir"
    owned = False
    try:
        client.make_dir("0:/IR")
        client.make_dir("0:/IR/Learned")
        reserved = {input_path.rsplit("/", 1)[1], output_path.rsplit("/", 1)[1]}
        if any(name in reserved for name, is_dir in client.list_files("0:/IR/Learned")
               if not is_dir):
            raise AssertionError("reserved IR decode fixture already exists")
        client.write_file(input_path, ir_nec_decode_fixture())
        owned = True
        response = client.request(0x60, {0x61}, b"ir decode", timeout=10)
        if b"Usage: ir decode" not in response:
            raise AssertionError("missing IR decode input was not rejected")
        response = client.request(
            0x60, {0x61}, f"ir decode {input_path} {output_path}".encode(), timeout=10)
        if b"File successfully decoded" not in response:
            raise AssertionError("IR RAW file conversion failed")
        converted = client.read_file(output_path)
        if b"name: SyntheticNEC" not in converted or b"type: parsed" not in converted or \
                b"protocol: NEC" not in converted:
            raise AssertionError("IR conversion did not produce the expected parsed NEC record")
        response = client.request(0x60, {0x61}, f"ir decode {input_path}".encode(), timeout=10)
        if b"Protocol: NEC" not in response or b"File successfully decoded" not in response:
            raise AssertionError("console-only IR decode did not report NEC")
        response = client.request(
            0x60, {0x61}, f"ir decode {input_path} {input_path}".encode(), timeout=10)
        if b"Usage: ir decode" not in response:
            raise AssertionError("identical IR input/output paths were not rejected")
    finally:
        if owned:
            for path in (input_path, output_path):
                try:
                    client.delete_file(path)
                except (OSError, TimeoutError, RpcNackError):
                    pass
    return "Synthetic NEC RAW-to-parsed file output, console decode, and cleanup passed"


def run_ir_raw_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    try:
        client.make_dir("0:/IR")
        client.make_dir("0:/IR/Learned")
        if any(name == IR_RAW_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/IR/Learned") if not is_dir):
            raise AssertionError("reserved IR RAW fixture already exists")
        client.write_file(IR_RAW_FIXTURE, ir_raw_fixture())
    except Exception as error:
        try:
            client.delete_file(IR_RAW_FIXTURE)
        except (OSError, TimeoutError, RpcNackError):
            pass
        if isinstance(error, RpcNackError):
            raise HILSkip("IR RAW fixture storage unavailable") from error
        raise

    hold_active = False
    try:
        for _attempt in range(2):
            client = _reboot_menu(client, 3)
            _click(client, "down", 2)
            _click(client, "ok")
            commands = select_browser_item(
                client, "0:/IR/Learned", IR_RAW_FIXTURE.rsplit("/", 1)[1],
                False, file_change=True)
            command_title = _title_crc(commands)
            if _attempt == 0:
                _click(client, "ok")
            else:
                client.request(0x20, {0x06}, payload=bytes((BUTTONS["ok"],)), timeout=10)
                hold_active = True
            _wait_change(client, commands, 4.0)
            if _attempt == 1:
                time.sleep(3.0)
                held = client.request(0x13, {0x12}, timeout=8)
                if _title_crc(held) == command_title:
                    raise AssertionError("held RAW transmission stopped after one frame")
                client.request(0x21, {0x06}, payload=bytes((BUTTONS["ok"],)), timeout=10)
                hold_active = False
            _wait_title(client, command_title, 5.0)
            _click(client, "back")
        _click(client, "back")
        _click(client, "back")
        response = client.request(0x60, {0x61}, b"ir tx NEC 1", timeout=10)
        if b"Usage: ir tx" not in response:
            raise AssertionError("IR CLI did not recover after RAW transmission")
    finally:
        if hold_active:
            try:
                client.request(0x21, {0x06}, payload=bytes((BUTTONS["ok"],)), timeout=10)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.delete_file(IR_RAW_FIXTURE)
    return "RAW saved-file click and hold-to-repeat TX completed with release cleanup and responsive RPC"


SUBGHZ_TX_FILE_FIXTURE = "0:/SUBGHZ/_hil_tx_file.sub"


def subghz_rpc_expect_nack(client: M1Hil, command: int, payload: bytes, error: int) -> None:
    try:
        client.request(command, payload=payload, timeout=10)
    except RpcNackError as exception:
        if exception.response != bytes((error,)):
            raise AssertionError("unexpected Sub-GHz RPC error") from exception
    else:
        raise AssertionError("invalid Sub-GHz RPC state was accepted")


def subghz_tx_file_fixture() -> bytes:
    return (
        "Filetype: Flipper SubGhz Key File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: Princeton\nBit: 24\n"
        "Key: 00 00 00 00 00 74 BA DE\nTE: 403\nRepeat: 10\n"
    ).encode("ascii")


def subghz_native_noise_fixture() -> bytes:
    raw_line = next(line for line in subghz_decode_fixture().splitlines()
                    if line.startswith(b"RAW_Data: "))
    durations = (str(abs(int(value))) for value in raw_line.split()[1:])
    return (
        "Filetype: M1 SubGHz NOISE\nVersion: 0.9\n"
        "Frequency: 433920000\nModulation: OOK\nData: " +
        " ".join(durations) + "\n"
    ).encode("ascii")


def run_subghz_rpc_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    subghz_rpc_expect_nack(client, 0x91, b"", 0x03)
    subghz_rpc_expect_nack(client, 0x90, b"", 0x02)
    owned = False
    loaded = False
    try:
        if any(name == SUBGHZ_TX_FILE_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/SUBGHZ") if not is_dir):
            raise AssertionError("reserved Sub-GHz RPC fixture already exists")
        owned = True
        client.write_file(SUBGHZ_TX_FILE_FIXTURE, subghz_tx_file_fixture())
        for _cycle in range(2):
            client.request(0x90, payload=SUBGHZ_TX_FILE_FIXTURE.encode(), timeout=10)
            loaded = True
            subghz_rpc_expect_nack(
                client, 0x90, SUBGHZ_TX_FILE_FIXTURE.encode(), 0x03)
            client.request(0x91, timeout=10)
            subghz_rpc_expect_nack(client, 0x91, b"", 0x03)
            time.sleep(0.5)
            client.request(0x92, timeout=10)
            loaded = False
            if any(name == "_flipper_tmp.sgh"
                   for name, is_dir in client.list_files("0:/SUBGHZ") if not is_dir):
                raise AssertionError("Sub-GHz RPC temporary file was not removed")
        client.write_file(
            SUBGHZ_TX_FILE_FIXTURE,
            b"Filetype: M1 SubGHz NOISE\nVersion: 0.9\n"
            b"Frequency: 433920000\nModulation: OOK\n")
        subghz_rpc_expect_nack(
            client, 0x90, SUBGHZ_TX_FILE_FIXTURE.encode(), 0x0D)
    finally:
        if loaded:
            client.request(0x92, timeout=10)
        if owned:
            client.delete_file(SUBGHZ_TX_FILE_FIXTURE)
    client.info()
    return "Sub-GHz RPC load/press/release, active-state rejection, cleanup, and re-entry passed"


def run_ir_rpc_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    fixture = "0:/IR/_hil_rpc.ir"
    valid = (b"Filetype: IR signals file\nVersion: 1\n#\n"
             b"name: Power\ntype: parsed\nprotocol: NEC\n"
             b"address: 01 00 00 00\ncommand: 02 00 00 00\n#\n"
             b"name: Raw\ntype: raw\nfrequency: 38000\nduty_cycle: 0.330000\n"
             b"data: 100 200 300 400\n")
    subghz_rpc_expect_nack(client, 0x9E, b"", 0x03)
    subghz_rpc_expect_nack(client, 0x9C, b"", 0x02)
    subghz_rpc_expect_nack(client, 0x9E, b"x", 0x02)
    owned = False
    loaded = False
    sending = False
    try:
        client.make_dir("0:/IR")
        if any(name == fixture.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/IR") if not is_dir):
            raise AssertionError("reserved IR RPC fixture already exists")
        client.write_file(fixture, b"Filetype: IR signals file\nVersion: 1\n")
        owned = True
        subghz_rpc_expect_nack(client, 0x9C, fixture.encode(), 0x0D)
        client.write_file(fixture, valid)
        print("IR RPC: load valid")
        client.request(0x9C, payload=fixture.encode(), timeout=10)
        loaded = True
        subghz_rpc_expect_nack(client, 0x9C, fixture.encode(), 0x03)
        print("IR RPC: one-shot parsed")
        client.request(0x9F, payload=b"\x01Power", timeout=10)
        time.sleep(0.3)
        print("IR RPC: one-shot RAW")
        client.request(0x9F, payload=b"\x00\x01\x00", timeout=10)
        time.sleep(0.3)
        print("IR RPC: held parsed press")
        client.request(0x9D, payload=b"\x01Power", timeout=10)
        sending = True
        subghz_rpc_expect_nack(client, 0x9D, b"\x00\x00\x00", 0x03)
        time.sleep(0.3)
        print("IR RPC: release")
        client.request(0x9E, timeout=10)
        sending = False
        print("IR RPC: release acknowledged")
        subghz_rpc_expect_nack(client, 0x9E, b"", 0x03)
        print("IR RPC: idle release rejected")
        print("IR RPC: missing-name rejection")
        subghz_rpc_expect_nack(client, 0x9F, b"\x01Missing", 0x03)
        print("IR RPC: missing name rejected")
        print("IR RPC: malformed-index rejection")
        subghz_rpc_expect_nack(client, 0x9D, b"\x00\x00", 0x03)
        print("IR RPC: malformed index rejected")
    finally:
        if sending:
            client.request(0x9E, timeout=10)
        if loaded:
            print("IR RPC: final loaded-state check")
            subghz_rpc_expect_nack(client, 0x9E, b"", 0x03)
        if owned:
            print("IR RPC: delete fixture")
            client.delete_file(fixture)
    print("IR RPC: final health check")
    client.request(0x01, {0x02})
    return "IR RPC load, name/index held and one-shot TX, state rejection, and cleanup passed"


def run_subghz_cli_tx_file(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(
        0x60, {0x61}, f"subghz tx_from_file {SUBGHZ_TX_FILE_FIXTURE} 0".encode(),
        timeout=10)
    if b"Usage: subghz tx_from_file" not in response:
        raise AssertionError("invalid Sub-GHz file TX command was not rejected")
    owned = False
    try:
        if any(name == SUBGHZ_TX_FILE_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/SUBGHZ") if not is_dir):
            raise AssertionError("reserved Sub-GHz TX fixture already exists")
        owned = True
        client.write_file(SUBGHZ_TX_FILE_FIXTURE, subghz_tx_file_fixture())
        response = client.request(
            0x60, {0x61},
            f"subghz tx_from_file {SUBGHZ_TX_FILE_FIXTURE} 1 0".encode(), timeout=15)
        if b"TX complete" not in response:
            raise AssertionError("Sub-GHz key-file transmission failed")
        for fixture, repeat in ((subghz_decode_fixture(), 2),
                                (subghz_native_noise_fixture(), 1)):
            client.write_file(SUBGHZ_TX_FILE_FIXTURE, fixture)
            response = client.request(
                0x60, {0x61},
                f"subghz tx_from_file {SUBGHZ_TX_FILE_FIXTURE} {repeat} 0".encode(),
                timeout=15)
            if b"TX complete" not in response:
                raise AssertionError("Sub-GHz RAW-file transmission failed")
        if any(name == "_flipper_tmp.sgh" for name, is_dir in client.list_files("0:/SUBGHZ")
               if not is_dir):
            raise AssertionError("Sub-GHz converted replay file was not removed")
    finally:
        if owned:
            client.delete_file(SUBGHZ_TX_FILE_FIXTURE)
    return "Sub-GHz key, Flipper RAW, and native NOISE CLI TX passed; temporary files removed"


def run_nfc_cli_scanner(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(0x60, {0x61}, b"nfc scanner -x", timeout=10)
    if b"Usage: nfc scanner" not in response:
        raise AssertionError("invalid NFC scanner option was not rejected")
    for command in (b"nfc scanner", b"nfc scanner --tree"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Protocols detected:" not in response:
            raise AssertionError("NFC scanner did not return a protocol report")
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after scanner sessions")
    return "NFC scanner plain/tree no-card reports, cleanup, and subsequent RPC passed"


def run_nfc_cli_raw(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for command in (b"nfc raw -p unknown -d 0300", b"nfc raw -p 15 -x -d 022B",
                    b"nfc raw -p 15 -d 0"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: nfc raw" not in response:
            raise AssertionError("invalid NFC raw command was not rejected")
    for command in (b"nfc raw -p 15 -c -s -t 4192 -d 022B",
                    b"nfc raw --data 022B --timeout 0 --crc --select --protocol 15",
                    b"nfc raw -p 14a -k -c -d 0300", b"nfc raw -p iso14a -c -d 0300",
                    b"nfc raw -p 14b -c -d 050000",
                    b"nfc raw -p felica -c -d 0600"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b'Error: "No card"' not in response:
            raise AssertionError("NFC raw no-card exchange did not complete cleanly")
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after raw sessions")
    return "NFC-A/B/F/V raw CRC/select/timeout/keep-field cleanup and subsequent RPC passed"


def run_nfc_cli_dump(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    fixture = "0:/NFC/_hil_dump.nfc"
    if any(name == fixture.rsplit("/", 1)[1]
           for name, is_dir in client.list_files("0:/NFC") if not is_dir):
        raise AssertionError("reserved NFC dump fixture already exists")
    for command in (b"nfc dump -t 0", b"nfc dump -p unknown", b"nfc dump -k 00",
                    b"nfc dump -k 0001020304050607GG"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: nfc dump" not in response:
            raise AssertionError("invalid NFC dump command was not rejected")
    for command in (b"nfc dump -t 250",
                    f"nfc dump -t 250 -k 0102aAff -f {fixture}".encode(),
                    b"nfc dump -t 250 --key 000102030405060708090A0B0C0D0E0F",
                    b"nfc dump -p mfc -t 250"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Error: card not present" not in response:
            raise AssertionError("NFC dump no-card read did not complete cleanly")
    if any(name == fixture.rsplit("/", 1)[1]
           for name, is_dir in client.list_files("0:/NFC") if not is_dir):
        raise AssertionError("no-card NFC dump created a file")
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after dump sessions")
    return "NFC CLI dump protocol/key arguments, no-card timeouts, file preservation, and subsequent RPC passed; no authentication claim"


def run_nfc_cli_apdu(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for command in (b"nfc apdu", b"nfc apdu -p 17 -d 00", b"nfc apdu -d 0"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: nfc apdu" not in response:
            raise AssertionError("invalid NFC APDU command was not rejected")
    for command in (b"nfc apdu -d 00", b"nfc apdu -p 4a -d 00",
                    b"nfc apdu -p 4b -d 00", b"nfc apdu -p 15 -d 022B"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b'Error: "No card"' not in response:
            raise AssertionError("NFC APDU no-card exchange did not complete cleanly")
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after APDU sessions")
    return "NFC CLI auto/4A/4B/15 APDU no-card cleanup and subsequent RPC passed"


def run_nfc_cli_mfu(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for command in (b"nfc mfu rdbl", b"nfc mfu wrbl -b 4 -d 00",
                    b"nfc mfu wrbl -b 256 -d 00000000", b"nfc mfu info -x"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: nfc mfu" not in response:
            raise AssertionError("invalid NFC MFU command was not rejected")
    for command in (b"nfc mfu info", b"nfc mfu rdbl -b 4",
                    b"nfc mfu wrbl -b 4 -d 00000000"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b'Error: "No card"' not in response:
            raise AssertionError("NFC MFU no-card operation did not complete cleanly")
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after MFU sessions")
    return "NFC MFU info/read/write argument checks, no-card cleanup, and subsequent RPC passed; no physical read/write"


def run_nfc_cli_field(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(0x60, {0x61}, b"nfc", timeout=10)
    if b"Usage: nfc field" not in response:
        raise AssertionError("invalid NFC CLI command was not rejected")
    for _attempt in range(2):
        response = client.request(0x60, {0x61}, b"nfc field", timeout=10)
        if b"NFC field: present" not in response and b"NFC field: absent" not in response:
            raise AssertionError("NFC field detector did not complete")
    response = client.request(0x60, {0x61}, b"nfc", timeout=10)
    if b"Usage: nfc field" not in response:
        raise AssertionError("NFC CLI did not recover after field detection")
    return "NFC CLI field detection completed twice and subsequent RPC passed"


NFC_RPC_FIXTURE = "0:/NFC/_hil_rpc.nfc"


def run_nfc_cli_emulate(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    owned = False
    for command in (b"nfc emulate", b"nfc emulate -f"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage:" not in response:
            raise AssertionError("invalid NFC emulation command was not rejected")
    try:
        if any(name == NFC_RPC_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/NFC") if not is_dir):
            raise AssertionError("reserved NFC CLI fixture already exists")
        owned = True
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: ISO14443-3A\nUID: 01 02 03 04\n"
            b"ATQA: 04 00\nSAK: 08\n")
        for prefix in ("nfc emulate ", "nfc emulate -f ", "nfc emulate --file "):
            response = cli_request_with_etx(
                client, f"{prefix}{NFC_RPC_FIXTURE}".encode(), initial_delay=0.8)
            if b"Emulation complete" not in response:
                raise AssertionError("NFC CLI emulation did not complete")
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: ISO15693\nUID: E0 04 02 01 76 54 32 10\n"
            b"Block Count: 2\nBlock Size: 4\n"
            b"Block 0: 00 01 02 03\nBlock 1: 04 05 06 07\n")
        response = cli_request_with_etx(
            client, f"nfc emulate -f {NFC_RPC_FIXTURE}".encode(), initial_delay=0.8)
        if b"Emulation complete" not in response:
            raise AssertionError("NFC-V CLI emulation did not complete")
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: SLIX\nUID: E0 04 01 08 04 03 02 01\n"
            b"Capabilities: AcceptAllPasswords\nPrivacy Mode: true\n"
            b"Block Count: 2\nBlock Size: 4\n"
            b"Block 0: 00 01 02 03\nBlock 1: 04 05 06 07\n")
        response = cli_request_with_etx(
            client, f"nfc emulate --file {NFC_RPC_FIXTURE}".encode(), initial_delay=0.8)
        if b"Emulation complete" not in response:
            raise AssertionError("SLIX CLI emulation did not complete")
        pages = b"".join(
            f"Page {page}: 00 00 00 00\n".encode() for page in range(231))
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: Ultralight/NTAG\nUID: 04 01 02 03 04 05 06\n"
            b"ATQA: 44 00\nSAK: 00\n"
            b"Signature: " + b"00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F "
                             b"10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F\n" +
            b"Mifare version: 00 04 04 05 02 01 13 03\n"
            b"Counter 0: 1\nCounter 1: 256\nCounter 2: 65536\n"
            b"Tearing 0: 00\nTearing 1: BD\nTearing 2: FF\n"
            b"Failed authentication attempts: 2\n"
            b"Pages total: 231\nPages read: 231\n" + pages)
        response = cli_request_with_etx(
            client, f"nfc emulate -f {NFC_RPC_FIXTURE}".encode(), initial_delay=0.8)
        if b"Emulation complete" not in response:
            raise AssertionError("NTAG I2C CLI emulation did not complete")
        page_data = [bytearray(4) for _ in range(45)]
        page_data[41][0] = 0x40
        page_data[41][2] = 4
        page_data[41][3] = 4
        page_data[42][0] = 0xD8
        page_data[43][:] = b"\x01\x02\x03\x04"
        page_data[44][0:2] = b"\xAB\xCD"
        pages = b"".join(
            f"Page {page}: {' '.join(f'{value:02X}' for value in values)}\n".encode()
            for page, values in enumerate(page_data))
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: Ultralight/NTAG\nUID: 04 02 03 04 05 06 07\n"
            b"ATQA: 44 00\nSAK: 00\n"
            b"Mifare version: 00 04 04 02 01 00 0F 03\n"
            b"Counter 0: 0\nCounter 1: 0\nCounter 2: 42\n"
            b"Tearing 0: BD\nTearing 1: BD\nTearing 2: BD\n"
            b"Failed authentication attempts: 0\n"
            b"Pages total: 45\nPages read: 45\n" + pages)
        response = cli_request_with_etx(
            client, f"nfc emulate --file {NFC_RPC_FIXTURE}".encode(), initial_delay=0.8)
        if b"Emulation complete" not in response:
            raise AssertionError("password-protected NTAG CLI emulation did not complete")
    finally:
        if owned:
            client.delete_file(NFC_RPC_FIXTURE)
    response = client.request(0x60, {0x61}, b"nfc emulate", timeout=10)
    if b"Usage:" not in response:
        raise AssertionError("NFC CLI did not recover after emulation")
    return "NFC CLI positional/-f/--file NFC-A, NFC-V, SLIX, NTAG I2C, and password-protected NTAG213 saved-card emulation completed with cleanup and subsequent RPC; no reader claim"


def run_nfc_rpc_emulate(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    owned = False
    loaded = False
    app_rpc_expect_nack(client, 0x9A, b"", 0x03)
    try:
        if any(name == NFC_RPC_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/NFC") if not is_dir):
            raise AssertionError("reserved NFC RPC fixture already exists")
        owned = True
        client.write_file(
            NFC_RPC_FIXTURE,
            b"Filetype: Flipper NFC device\nVersion: 4\n"
            b"Device type: ISO14443-3A\nUID: 01 02 03 04 05 06 07 08 09 0A\n"
            b"ATQA: 04 00\nSAK: 08\n")
        for _cycle in range(2):
            if _cycle == 1:
                client.write_file(
                    NFC_RPC_FIXTURE,
                    b"Filetype: Flipper NFC device\nVersion: 4\n"
                    b"Device type: ISO14443-4A\nUID: 01 02 03 04 05 06 07 08 09 0A\n"
                    b"ATQA: 04 00\nSAK: 60\n"
                    b"ATS: 07 78 80 42 02 AA BB\n")
            client.request(0x99, payload=NFC_RPC_FIXTURE.encode(), timeout=10)
            loaded = True
            app_rpc_expect_nack(client, 0x99, NFC_RPC_FIXTURE.encode(), 0x03)
            client.request(0x9A, timeout=10)
            app_rpc_expect_nack(client, 0x9A, b"", 0x03)
            client.request(0x9B, timeout=10)
            loaded = False
            app_rpc_expect_nack(client, 0x9B, b"", 0x03)
        client.write_file(NFC_RPC_FIXTURE, b"Filetype: invalid\n")
        app_rpc_expect_nack(client, 0x99, NFC_RPC_FIXTURE.encode(), 0x0D)
    finally:
        if loaded:
            client.request(0x9B, timeout=10)
        if owned:
            client.delete_file(NFC_RPC_FIXTURE)
    return "NFC RPC load/emulate/stop, rejection, cleanup, and re-entry passed; no reader validation claimed"


def run_nfc_rpc_read(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    app_rpc_expect_nack(client, 0xA0, b"x", 0x02)
    for _attempt in range(2):
        response = client.request(0xA0, {0xA1}, timeout=10)
        if len(response) < 4 or response[3] > 10 or len(response) != response[3] + 4:
            raise AssertionError("invalid NFC RPC read response")
        if response[0] == 0 and response[3] != 0:
            raise AssertionError("NFC RPC read found flag is inconsistent")
    client.info()
    return "NFC RPC read returned two bounded responses and recovered; no physical card claim"


def run_nfc_rpc_apdu(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for payload in (b"\x04\x01\x00\x00", b"\x00\x02\x00\x01", b"\x00\x00\x00"):
        app_rpc_expect_nack(client, 0xA2, payload, 0x02)
    for protocol in range(4):
        app_rpc_expect_nack(client, 0xA2, bytes((protocol, 1, 0, 0)), 0x0C)
    client.request(0x01, {0x02}, timeout=5)
    client.info()
    return "NFC RPC APDU rejected malformed input and cleaned up four no-card sessions; no card response claimed"


RFID_RPC_FIXTURE = "0:/RFID/_hil_rpc.rfid"


def app_rpc_expect_nack(client: M1Hil, command: int, payload: bytes, error: int) -> None:
    try:
        client.request(command, payload=payload, timeout=10)
    except RpcNackError as nack:
        if nack.response != bytes((error,)):
            raise AssertionError("unexpected RFID RPC error") from None
    else:
        raise AssertionError("invalid RFID RPC state was accepted")


RFID_CLI_RAW_FIXTURE = "0:/RFID/_hil_cli_raw.rfid"
RFID_CLI_CAPTURE_FIXTURE = "0:/RFID/_hil_cli_capture.rfid"
RFID_CLI_TEMP = "_cli_typed.rfid"


def run_rfid_cli(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    reserved = {RFID_CLI_RAW_FIXTURE.rsplit("/", 1)[1],
                RFID_CLI_CAPTURE_FIXTURE.rsplit("/", 1)[1], RFID_CLI_TEMP}
    if any(name in reserved for name, is_dir in client.list_files("0:/RFID") if not is_dir):
        raise AssertionError("reserved RFID CLI fixture already exists")
    for command in (
        b"rfid read automatic", b"rfid emulate EM4100 00",
        b"rfid write Unknown 00", b"rfid raw_emulate",
    ):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: rfid" not in response and b"failed" not in response:
            raise AssertionError("invalid RFID CLI input was not rejected")
    print("RFID CLI: cancelable read", flush=True)
    response = cli_request_with_etx(client, b"rfid read psk", initial_delay=1.5)
    if not response or b"Usage: rfid" in response or b"busy" in response:
        raise AssertionError("RFID CLI read did not stop after Ctrl+C")

    print("RFID CLI: typed emulation", flush=True)
    response = cli_request_with_etx(
        client, b"rfid emulate EM4100 0102030405", initial_delay=1.5)
    if b"Emulation complete" not in response:
        raise AssertionError("typed RFID CLI emulation failed")
    print("RFID CLI: typed write", flush=True)
    response = cli_request_with_etx(
        client, b"rfid write EM4100 0102030405", initial_delay=1.5)
    if b"Write complete" not in response:
        raise AssertionError("typed RFID CLI write lifecycle failed")

    owned = False
    try:
        client.write_file(RFID_CLI_RAW_FIXTURE, raw_emulation_fixture(8))
        owned = True
        print("RFID CLI: RAW emulation", flush=True)
        response = cli_request_with_etx(
            client, f"rfid raw_emulate {RFID_CLI_RAW_FIXTURE}".encode(), initial_delay=1.5)
        if b"Emulation complete" not in response:
            raise AssertionError("RFID CLI RAW emulation failed")
        print("RFID CLI: overwrite protection", flush=True)
        response = client.request(0x60, {0x61},
            f"rfid raw_read ask {RFID_CLI_RAW_FIXTURE}".encode(), timeout=15)
        if b"RAW capture failed" not in response:
            raise AssertionError("RAW CLI capture overwrote an existing file")
        print("RFID CLI: Ctrl+C capture retention", flush=True)
        response = cli_request_with_etx(
            client, f"rfid raw_read ask {RFID_CLI_CAPTURE_FIXTURE}".encode(), initial_delay=1.5)
        if b"RAW capture saved" not in response:
            raise AssertionError("RAW CLI capture did not stop and save after Ctrl+C")
        if not client.read_file(RFID_CLI_CAPTURE_FIXTURE):
            raise AssertionError("canceled RAW CLI capture did not retain its file")
        response = client.request(0x60, {0x61},
            f"rfid raw_analyze {RFID_CLI_RAW_FIXTURE}".encode(), timeout=15)
        if b"Protocol:" not in response or b"Pulses: 8" not in response:
            raise AssertionError("RAW CLI analysis did not parse the synthetic fixture")
    finally:
        if owned:
            client.delete_file(RFID_CLI_RAW_FIXTURE)
            client.delete_file(RFID_CLI_CAPTURE_FIXTURE)
    if any(name == RFID_CLI_TEMP for name, is_dir in client.list_files("0:/RFID") if not is_dir):
        raise AssertionError("RFID CLI temporary typed file was not removed")
    print("RFID CLI: final RPC", flush=True)
    client.info()
    return ("RFID CLI aliases, typed/RAW emulation, RAW capture retention/protection/analysis, write lifecycle, and Ctrl+C read passed; "
            "no physical card claim")


def run_rfid_rpc_emulate(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    owned = False
    loaded = False
    app_rpc_expect_nack(client, 0x94, b"", 0x03)
    app_rpc_expect_nack(client, 0x96, b"", 0x03)
    app_rpc_expect_nack(client, 0x97, b"\x04", 0x02)
    try:
        if any(name == RFID_RPC_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/RFID") if not is_dir):
            raise AssertionError("reserved RFID RPC fixture already exists")
        owned = True
        client.write_file(
            RFID_RPC_FIXTURE,
            b"Filetype: M1 RFID PACKET\nVersion: 0.8\n"
            b"Packettype: EM4100\nHData: 01 02 03 04 05\n")
        print("RFID RPC: typed emulation", flush=True)
        for _cycle in range(2):
            client.request(0x93, payload=RFID_RPC_FIXTURE.encode(), timeout=10)
            loaded = True
            app_rpc_expect_nack(client, 0x93, RFID_RPC_FIXTURE.encode(), 0x03)
            client.request(0x94, timeout=10)
            app_rpc_expect_nack(client, 0x94, b"", 0x03)
            client.request(0x95, timeout=10)
            loaded = False
            app_rpc_expect_nack(client, 0x95, b"", 0x03)
        print("RFID RPC: typed write", flush=True)
        client.request(0x93, payload=RFID_RPC_FIXTURE.encode(), timeout=10)
        loaded = True
        client.request(0x96, timeout=10)
        client.request(0x95, timeout=10)
        loaded = False
        print("RFID RPC: RAW emulation", flush=True)
        client.write_file(RFID_RPC_FIXTURE, raw_emulation_fixture(8))
        client.request(0x93, payload=RFID_RPC_FIXTURE.encode(), timeout=10)
        loaded = True
        app_rpc_expect_nack(client, 0x96, b"", 0x03)
        client.request(0x94, timeout=10)
        app_rpc_expect_nack(client, 0x94, b"", 0x03)
        client.request(0x95, timeout=10)
        loaded = False
        print("RFID RPC: malformed file", flush=True)
        client.write_file(RFID_RPC_FIXTURE, b"Filetype: invalid\n")
        app_rpc_expect_nack(client, 0x93, RFID_RPC_FIXTURE.encode(), 0x0D)
    finally:
        if loaded:
            client.request(0x95, timeout=10)
        if owned:
            client.delete_file(RFID_RPC_FIXTURE)
    for index, mode in enumerate((b"", b"\x02"), 1):
        print(f"RFID RPC: read {index}", flush=True)
        response = client.request(0x97, {0x98}, payload=mode, timeout=15)
        valid_empty = len(response) == 1 and response[0] == 0
        valid_tag = (len(response) >= 4 and response[0] == 1 and
                     response[2] + 3 == len(response))
        if not (valid_empty or valid_tag):
            raise AssertionError("RFID RPC read returned a malformed result")
    return "RFID RPC typed/RAW emulation, write sequencing, and bounded reads passed; no physical write/read claim"


def run_subghz_cli_rx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for command in (b"subghz rx 433920000 1", b"subghz rx 433920000 0 extra"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: subghz rx" not in response:
            raise AssertionError("invalid Sub-GHz RX command was not rejected")
    for command in (b"subghz rx", b"subghz rx 433920000 0"):
        response = cli_request_with_etx(client, command, initial_delay=0.8)
        if (b"No signal decoded" not in response and
                b"Packets received" not in response):
            raise AssertionError("Sub-GHz RX did not stop after Ctrl+C")
    client.info()
    return "continuous CLI RX stopped via Ctrl+C twice and subsequent RPC passed; no live decode claimed"


def run_subghz_cli_rx_raw(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(
        0x60, {0x61}, b"subghz rx_raw 433920000 0", timeout=10)
    if b"Usage: subghz rx_raw" not in response:
        raise AssertionError("invalid Sub-GHz RAW RX command was not rejected")
    for command in (b"subghz rx_raw", b"subghz rx_raw 433920000"):
        response = cli_request_with_etx(client, command, initial_delay=0.8)
        if (b"No signal captured" not in response and
                b"Samples received" not in response):
            raise AssertionError("Sub-GHz RAW RX did not stop after Ctrl+C")
    response = client.request(
        0x60, {0x61}, b"subghz rx_raw 433920000 0", timeout=10)
    if b"Usage: subghz rx_raw" not in response:
        raise AssertionError("Sub-GHz RAW RX did not recover after capture")
    return "continuous RAW CLI RX stopped via Ctrl+C twice and subsequent RPC passed; no ambient samples logged"


def run_subghz_cli_carrier(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    for command in (b"subghz tx_carrier 299999999", b"subghz rx_carrier 433920000 0"):
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Usage: subghz tx_carrier|rx_carrier" not in response:
            raise AssertionError("invalid Sub-GHz carrier command was not rejected")
    for command in (b"subghz rx_carrier 433920000", b"subghz tx_carrier 433920000"):
        response = cli_request_with_etx(client, command, initial_delay=0.8)
        if b"Carrier complete" not in response:
            raise AssertionError("Sub-GHz carrier session did not stop after Ctrl+C")
    client.info()
    return "continuous carrier RX and authorized TX stopped via Ctrl+C; subsequent RPC passed without off-air reception claims"


def run_subghz_cli_chat(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    response = client.request(0x60, {0x61}, b"subghz chat 433920000 1", timeout=10)
    if b"Usage: subghz chat" not in response:
        raise AssertionError("unsupported Sub-GHz chat device was accepted")
    response = cli_request_with_etx(
        client, b"subghz chat 433920000 0 Synthetic", initial_delay=0.8)
    if b"TX: 9 bytes" not in response or b"Chat complete" not in response:
        raise AssertionError("Sub-GHz chat one-shot TX/ETX lifecycle failed")
    response = cli_request_with_etx(
        client, b"subghz chat 433920000 0", b"Typed\r", initial_delay=0.8)
    if b"Typed" not in response or b"TX: 5 bytes" not in response or b"Chat complete" not in response:
        raise AssertionError("Sub-GHz interactive chat line input or TX failed")
    client.info()
    return "Sub-GHz chat one-shot and interactive packet TX, continuous RX, Ctrl+C, and RPC recovery passed; no peer claim"


def run_subghz_cli_encrypt(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    plain = "0:/SUBGHZ/_hil_plain.keys"
    encrypted = "0:/SUBGHZ/_hil_encrypted.keys"
    raw = "0:/SUBGHZ/_hil_raw.enc"
    paths = (plain, encrypted, raw)
    iv_hex = b"000102030405060708090A0B0C0D0E0F"
    owned = False
    try:
        reserved = {path.rsplit("/", 1)[1] for path in paths}
        if reserved.intersection(name for name, is_dir in client.list_files("0:/SUBGHZ")
                                 if not is_dir):
            raise AssertionError("reserved Sub-GHz encryption fixture already exists")
        owned = True
        print("Sub-GHz encryption: invalid input", flush=True)
        response = client.request(
            0x60, {0x61}, b"subghz encrypt_raw plain encrypted 00", timeout=10)
        if b"Usage: subghz encrypt_keeloq|encrypt_raw" not in response:
            raise AssertionError("invalid encryption IV was not rejected")
        print("Sub-GHz encryption: write fixture", flush=True)
        client.write_file(
            plain, b"0102030405060708:2:Synthetic\nAABBCCDDEEFF0011:1:Fixture\n")
        print("Sub-GHz encryption: KeeLoq command", flush=True)
        response = client.request(
            0x60, {0x61},
            b"subghz encrypt_keeloq " + plain.encode() + b" " + encrypted.encode() + b" " + iv_hex,
            timeout=15)
        if b"Encryption complete" not in response:
            raise AssertionError("KeeLoq file encryption failed")
        print("Sub-GHz encryption: verify container", flush=True)
        result = client.read_file(encrypted)
        if not result.startswith(b"M1KL\x01") or result[9:25] != bytes(range(16)):
            raise AssertionError("encrypted container header or IV mismatch")
        print("Sub-GHz encryption: RAW command", flush=True)
        response = client.request(
            0x60, {0x61},
            b"subghz encrypt_raw " + plain.encode() + b" " + raw.encode() + b" " + iv_hex,
            timeout=15)
        if b"Encryption complete" not in response:
            raise AssertionError("RAW file encryption failed")
        print("Sub-GHz encryption: missing input", flush=True)
        response = client.request(
            0x60, {0x61},
            b"subghz encrypt_raw 0:/SUBGHZ/_hil_missing " + raw.encode() + b" " + iv_hex,
            timeout=15)
        if b"Encryption failed" not in response:
            raise AssertionError("missing encryption input was not rejected")
        print("Sub-GHz encryption: final RPC", flush=True)
        response = client.request(
            0x60, {0x61}, b"subghz encrypt_raw plain encrypted 00", timeout=10)
        if b"Usage: subghz encrypt_keeloq|encrypt_raw" not in response:
            raise AssertionError("CLI did not recover after file encryption")
        return "both encryption commands produced M1 AES-256-CBC containers with the requested IV; cleanup passed"
    finally:
        if owned:
            for path in paths:
                try:
                    client.delete_file(path)
                except (OSError, RuntimeError, TimeoutError, ValueError, RpcNackError):
                    pass


def run_subghz_cli_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    print("Sub-GHz TX: invalid input", flush=True)
    response = client.request(0x60, {0x61}, b"subghz tx 1 433920000", timeout=10)
    if b"Usage: subghz tx" not in response:
        raise AssertionError("invalid Sub-GHz CLI command was not rejected")
    print("Sub-GHz TX: one repeat", flush=True)
    response = client.request(
        0x60, {0x61}, b"subghz tx 74BADE 433920000 403 1 0", timeout=15)
    if b"TX complete" not in response:
        raise AssertionError("Sub-GHz CLI transmission failed")
    print("Sub-GHz TX: Ctrl+C cancellation", flush=True)
    response = cli_request_with_etx(
        client, b"subghz tx 74BADE 433920000 403 255 0", initial_delay=0.8)
    if b"TX failed: 8" not in response:
        raise AssertionError("Sub-GHz CLI transmission did not cancel after Ctrl+C")
    if any(name == "_cli_tx.sub" for name, is_dir in client.list_files("0:/SUBGHZ")
           if not is_dir):
        raise AssertionError("Sub-GHz CLI temporary key was not removed")
    print("Sub-GHz TX: final CLI", flush=True)
    response = client.request(0x60, {0x61}, b"subghz tx 1 433920000", timeout=10)
    if b"Usage: subghz tx" not in response:
        raise AssertionError("Sub-GHz CLI did not recover after transmission")
    return "Princeton CLI TX completed; temporary file removed and repeated CLI RPC passed"


SUBGHZ_DECODE_FIXTURE = "0:/SUBGHZ/_hil_decode.sub"
SUBGHZ_SETTINGS_PATH = "0:/System/settings.cfg"
SUBGHZ_GATES_IGNORED_MASK = 1 << 3


def subghz_gates_ignored(client: M1Hil) -> bool:
    settings = client.read_file(SUBGHZ_SETTINGS_PATH)
    match = re.search(br"(?m)^subghz_ignore=([0-9A-Fa-f]+)", settings)
    return bool(match and int(match.group(1), 16) & SUBGHZ_GATES_IGNORED_MASK)


def toggle_subghz_gates_filter(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 0)
    _click(client, "ok")
    _click(client, "left")
    _click(client, "down", 12)
    _click(client, "ok")
    _click(client, "down", 3)
    _click(client, "ok")
    for _ in range(4):
        _click(client, "back")
    return client


def subghz_decode_fixture() -> bytes:
    captured = (
        139, 374, 355, 138, 137, 346, 361, 132, 139, 362, 385, 104,
        143, 342, 387, 140, 105, 388, 359, 124, 129, 372, 377, 126,
        127, 344, 377, 126, 121, 396, 383, 104, 141, 342, 123, 374,
        127, 374, 127, 370, 127, 370, 127, 372, 383, 106, 371, 134,
    )
    samples = []
    for _frame in range(2):
        samples.extend(value if index % 2 == 0 else -value
                       for index, value in enumerate(captured))
        samples.append(-10000)
    return (
        "Filetype: Flipper SubGhz RAW File\nVersion: 1\n"
        "Frequency: 433920000\nPreset: FuriHalSubGhzPresetOok650Async\n"
        "Protocol: RAW\nRAW_Data: " + " ".join(map(str, samples)) + "\n"
    ).encode("ascii")


def run_subghz_decode_raw(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    owned = False
    restore_gates = subghz_gates_ignored(client)
    if restore_gates:
        client = toggle_subghz_gates_filter(client)
    try:
        if any(name == SUBGHZ_DECODE_FIXTURE.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/SUBGHZ") if not is_dir):
            raise AssertionError("reserved Sub-GHz decode fixture already exists")
        owned = True
        client.write_file(SUBGHZ_DECODE_FIXTURE, subghz_decode_fixture())
        response = client.request(
            0x60, {0x61}, f"subghz decode_raw {SUBGHZ_DECODE_FIXTURE}".encode(),
            timeout=15)
        if b"Princeton" not in response or b"555503" not in response:
            raise AssertionError("Princeton RAW fixture did not decode correctly")
    finally:
        if owned:
            client.delete_file(SUBGHZ_DECODE_FIXTURE)
        if restore_gates:
            client = toggle_subghz_gates_filter(client)
    return "Princeton RAW CLI decode returned the expected protocol and key; fixture and filter restored"


def ir_universal_entries(client: M1Hil, path: str) -> list[tuple[str, bool]]:
    deadline = time.monotonic() + 10
    while True:
        try:
            return client.list_files(path)
        except RpcNackError:
            try:
                client.make_dir(path)
            except (OSError, RuntimeError, TimeoutError, ValueError):
                pass
        except (OSError, RuntimeError, TimeoutError, ValueError):
            pass
        if time.monotonic() >= deadline:
            raise TimeoutError("universal asset directory was not ready")
        time.sleep(0.2)


def run_ir_cli_universal_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    path = "0:/IR/Universal/tv/_HIL_.ir"
    fixture = (
        b"Filetype: IR signals file\nVersion: 1\n\n#\n"
        b"name: _HIL_\ntype: parsed\nprotocol: NEC\n"
        b"address: 01 00 00 00\ncommand: 02 00 00 00\n\n#\n"
        b"name: _HIL_\ntype: parsed\nprotocol: NEC\n"
        b"address: 01 00 00 00\ncommand: 03 00 00 00\n"
    )
    wrote = False
    try:
        entries = ir_universal_entries(client, "0:/IR/Universal/tv")
        if any(name == "_HIL_.ir" and not is_dir for name, is_dir in entries):
            raise AssertionError("synthetic universal TX fixture already exists")
        client.write_file(path, fixture)
        wrote = True
        response = client.request(0x60, {0x61}, b"ir universal tv ../bad", timeout=10)
        if b"Invalid universal name" not in response:
            raise AssertionError("unsafe universal signal name was not rejected")
        response = client.request(0x60, {0x61}, b"ir universal tv _HIL_", timeout=20)
        if b"Transmit completed!" not in response:
            raise AssertionError("universal brand transmission or cleanup failed")
        return "two universal brand signals transmitted with invalid-path rejection and cleanup"
    finally:
        if wrote:
            client.delete_file(path)


def run_ir_cli_universal(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    path = "0:/IR/Universal/tv.ir"
    fixture = (
        b"Filetype: IR signals file\nVersion: 1\n\n#\n"
        b"name: Shared\ntype: parsed\nprotocol: NEC\n"
        b"address: 01 00 00 00\ncommand: 02 00 00 00\n\n#\n"
        b"name: Shared\ntype: parsed\nprotocol: NEC\n"
        b"address: 01 00 00 00\ncommand: 03 00 00 00\n\n#\n"
        b"name: Other\ntype: parsed\nprotocol: NEC\n"
        b"address: 01 00 00 00\ncommand: 04 00 00 00\n"
    )
    wrote = False
    try:
        entries = ir_universal_entries(client, "0:/IR/Universal")
        exists = any(name == "tv.ir" and not is_dir for name, is_dir in entries)
        if not exists:
            client.write_file(path, fixture)
            wrote = True
        response = client.request(0x60, {0x61}, b"ir universal list ac", timeout=10)
        if b"Invalid universal name" not in response:
            raise AssertionError("unavailable universal remote was not rejected")
        for attempt in range(2):
            try:
                response = client.request(0x60, {0x61}, b"ir universal list tv", timeout=10)
                break
            except TimeoutError:
                if attempt != 0:
                    raise
        if not exists:
            if response.count(b"\tShared\r\n") != 1 or response.count(b"\tOther\r\n") != 1:
                raise AssertionError("universal signal listing or duplicate suppression failed")
        elif b"Valid signals:\r\n\t" not in response:
            raise AssertionError("existing universal asset did not produce a signal listing")
        return "universal list returned each synthetic brand once and rejected an unavailable remote"
    finally:
        if wrote:
            client.delete_file(path)


def cli_request_with_etx(client: M1Hil, command: bytes, input_data: bytes | None = None,
                         initial_delay: float = 0.2) -> bytes:
    def cancel():
        time.sleep(initial_delay)
        if input_data:
            client.port.write(input_data)
            client.port.flush()
            time.sleep(0.2)
        client.port.write(b"\x03")
        client.port.flush()

    thread = threading.Thread(target=cancel, daemon=True)
    thread.start()
    try:
        return client.request(0x60, {0x61}, command, timeout=15)
    finally:
        thread.join(2)
        if thread.is_alive():
            raise AssertionError("CLI ETX injector did not finish")


def run_ir_cli_rx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    print("IR CLI: RAW RX", flush=True)
    response = cli_request_with_etx(client, b"ir rx raw")
    if b"Receiving INFRARED..." not in response:
        raise AssertionError("RAW IR listener did not start and return")
    print("IR CLI: decoded RX", flush=True)
    response = cli_request_with_etx(client, b"ir rx")
    if b"Receiving INFRARED..." not in response:
        raise AssertionError("decoded IR listener did not start and return")
    print("IR CLI: rejection after RX", flush=True)
    response = client.request(0x60, {0x61}, b"ir rx invalid", timeout=10)
    if b"Usage: ir tx" not in response:
        raise AssertionError("IR CLI did not recover after reception")
    return "continuous RAW and decoded IR RX with Ctrl+C plus subsequent CLI rejection passed without an external fixture"


def run_ir_cli_tx(client: M1Hil, artifacts: Path) -> str:
    del artifacts
    print("IR CLI: invalid TX", flush=True)
    response = client.request(0x60, {0x61}, b"ir tx NEC 1", timeout=10)
    if b"Usage: ir tx" not in response:
        raise AssertionError("invalid IR CLI command was not rejected")
    raw_512 = b"ir tx RAW F:38000 DC:33 " + b" ".join(
        str(index % 8 + 1).encode("ascii") for index in range(512)
    )
    for index, command in enumerate((
        b"ir tx NEC 07 02",
        b"ir tx RAW F:38000 DC:33 9000 4500 560 560",
        raw_512,
        b"mtest 40 2 7 2 0",
    )):
        print(f"IR CLI: TX mode {index}", flush=True)
        response = client.request(0x60, {0x61}, command, timeout=10)
        if b"Transmit completed!" not in response:
            raise AssertionError("IR CLI transmission or cleanup failed")
    print("IR CLI: rejection after TX", flush=True)
    response = client.request(0x60, {0x61}, b"ir tx NEC 1", timeout=10)
    if b"Usage: ir tx" not in response:
        raise AssertionError("IR CLI did not recover after transmission")
    return "parsed, RAW, 512-sample RAW, and legacy TX completed; CLI RPC remained responsive"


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


def _run_ota_catalog_once(client: M1Hil, artifacts: Path, esp32: bool) -> str:
    original_sources = None
    try:
        client = _reboot_settings(client)
        source_text = client.read_file("0:/System/fw_sources.txt")
        limited_sources = re.sub(rb"(?m)^(Max_releases:\s*)\d+", rb"\g<1>1", source_text)
        if limited_sources != source_text:
            original_sources = source_text
            client.write_file("0:/System/fw_sources.txt", limited_sources)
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
            releases = _wait_ota_list(client, sources, 120.0)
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
        try:
            if original_sources is not None:
                client.write_file("0:/System/fw_sources.txt", original_sources)
        finally:
            client.close()

    return "Hapax and SiN360 release catalogs reached; BACK cancelled before download"


def run_ota_catalog(client: M1Hil, artifacts: Path, esp32: bool) -> str:
    for attempt in range(2):
        try:
            return _run_ota_catalog_once(client, artifacts, esp32)
        except (AssertionError, TimeoutError):
            if attempt != 0:
                raise
        client = connect(client.port.port, client.port.baudrate, timeout=20)
    raise AssertionError("unreachable OTA retry state")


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
    HilCase("rfid-raw-ask-capture", "RFID RAW ASK capture and file cleanup", run_rfid_raw_ask_case),
    HilCase("rfid-raw-psk-capture", "RFID RAW PSK capture and file cleanup", run_rfid_raw_psk_case),
    HilCase("rfid-raw-emulation", "RFID Saved RAW emulation lifecycle and file cleanup", run_rfid_raw_emulation_case),
    HilCase("rfid-write-password-cancel", "RFID Write + Password entry and cancellation", run_rfid_write_password_cancel_case),
    HilCase("nfc-menu-audit", "Recursive NFC menu responsiveness", run_nfc_menu_audit),
    HilCase("nfc-read-stability", "NFC Read cancellation and module re-entry", run_nfc_read_cancel_case),
    HilCase("nfc-ndef-key-editor", "NFC NDEF flexible key editor lifecycle", run_nfc_ndef_key_case),
    HilCase("nfc-ulc-key-store", "NFC ULC persistent key add/select/delete lifecycle", run_nfc_ulc_key_store_case),
    HilCase("nfc-mfc-key-store", "NFC MFC persistent key add/view/delete lifecycle", run_nfc_mfc_key_store_case),
    HilCase("nfc-desfire-info", "NFC DESFire saved-file Info paging and application selection", run_nfc_desfire_info_case),
    HilCase("nfc-desfire-key-editor", "NFC DESFire custom-key editor lifecycle", run_nfc_desfire_key_case),
    HilCase("nfc-desfire-read-cancel", "NFC default-key DESFire read cancellation", run_nfc_desfire_read_case),
    HilCase("nfc-xiaomi-auth-cancel", "NFC Xiaomi authentication cancellation", run_nfc_xiaomi_auth_case),
    HilCase("nfc-type4-read-cancel", "NFC Type 4 Tag read cancellation", run_nfc_type4_read_case),
    HilCase("nfc-emv-read-cancel", "NFC EMV read cancellation", run_nfc_emv_read_case),
    HilCase("nfc-ntag4xx-read-cancel", "NFC NTAG4xx read cancellation", run_nfc_ntag4xx_read_case),
    HilCase("nfc-felica-read-cancel", "NFC FeliCa read cancellation", run_nfc_felica_read_case),
    HilCase("nfc-st25tb-read-cancel", "NFC ST25TB read cancellation", run_nfc_st25tb_read_case),
    HilCase("nfc-slix-read-cancel", "NFC SLIX read cancellation", run_nfc_slix_read_case),
    HilCase("nfc-mfc-plus-read-cancel", "NFC MIFARE Plus read cancellation", run_nfc_mfc_plus_read_case),
    HilCase("nfc-nfcv-read-cancel", "NFC ISO15693-3 read cancellation", run_nfc_nfcv_read_case),
    HilCase("nfc-3a-read-cancel", "NFC ISO14443-3A read cancellation", run_nfc_3a_read_case),
    HilCase("nfc-3b-read-cancel", "NFC ISO14443-3B read cancellation", run_nfc_3b_read_case),
    HilCase("nfc-4a-read-cancel", "NFC ISO14443-4A read cancellation", run_nfc_4a_read_case),
    HilCase("nfc-4b-read-cancel", "NFC ISO14443-4B read cancellation", run_nfc_4b_read_case),
    HilCase("nfc-ntag4xx-info", "NFC NTAG4xx saved version and model Info", run_nfc_ntag4xx_info_case),
    HilCase("nfc-st25tb-info", "NFC ST25TB typed 128-block and OTP saved Info", run_nfc_st25tb_info_case),
    HilCase("nfc-slix-info", "NFC SLIX saved UID model identification", run_nfc_slix_info_case),
    HilCase("nfc-mfc-plus-info", "NFC MIFARE Plus SL2 saved Classic data", run_nfc_mfc_plus_info_case),
    HilCase("nfc-mfc-plus-ats-info", "NFC MIFARE Plus SL1 ATS saved Classic data", run_nfc_mfc_plus_ats_info_case),
    HilCase("nfc-mfc-plus-ev-info", "NFC MIFARE Plus EV1 saved version and model Info", run_nfc_mfc_plus_ev_info_case),
    HilCase("nfc-t4t-ndef-info", "NFC Type 4 saved repeated-line NDEF Info", run_nfc_t4t_ndef_info_case),
    HilCase("nfc-nfcb-info", "NFC ISO14443-4B Momentum metadata and NDEF saved Info", run_nfc_nfcb_info_case),
    HilCase("nfc-emv-info", "NFC EMV Momentum application fields saved Info", run_nfc_emv_info_case),
    HilCase("nfc-trt-info", "NFC TRT saved-ticket parsing and Info", run_nfc_trt_info_case),
    HilCase("nfc-mykey-info", "NFC MyKey saved-card parsing and transaction Info", run_nfc_mykey_info_case),
    HilCase("nfc-csc-info", "NFC CSC saved-card balance and top-up Info", run_nfc_csc_info_case),
    HilCase("nfc-hworld-info", "NFC H World saved-card room and date Info", run_nfc_hworld_info_case),
    HilCase("nfc-metromoney-info", "NFC Metromoney saved-card balance Info", run_nfc_metromoney_info_case),
    HilCase("nfc-washcity-info", "NFC WashCity saved-card balance Info", run_nfc_washcity_info_case),
    HilCase("nfc-microel-info", "NFC Microel saved-card credit Info", run_nfc_microel_info_case),
    HilCase("nfc-mizip-info", "NFC MiZIP saved-card credit Info", run_nfc_mizip_info_case),
    HilCase("nfc-hi-info", "NFC HI saved-card UID Info", run_nfc_hi_info_case),
    HilCase("nfc-hid-info", "NFC HID saved-card credential Info", run_nfc_hid_info_case),
    HilCase("nfc-aime-info", "NFC Aime saved-card access-code Info", run_nfc_aime_info_case),
    HilCase("nfc-two-cities-info", "NFC Two Cities 4K saved-card Info", run_nfc_two_cities_info_case),
    HilCase("nfc-banapass-info", "NFC Banapass saved-card access/data Info", run_nfc_banapass_info_case),
    HilCase("nfc-umarsh-info", "NFC Umarsh saved-card summary and date Info", run_nfc_umarsh_info_case),
    HilCase("nfc-myki-info", "NFC Myki DESFire saved-card number Info", run_nfc_myki_info_case),
    HilCase("nfc-itso-info", "NFC ITSO DESFire saved-card number and expiry Info", run_nfc_itso_info_case),
    HilCase("nfc-opal-info", "NFC Opal DESFire saved-card Info", run_nfc_opal_info_case),
    HilCase("nfc-all-in-one-info", "NFC All-In-One saved-card serial and rides Info", run_nfc_all_in_one_info_case),
    HilCase("nfc-smartrider-info", "NFC Smartrider saved-card values and trip history Info", run_nfc_smartrider_info_case),
    HilCase("nfc-bip-info", "NFC Bip saved-card values and history Info", run_nfc_bip_info_case),
    HilCase("nfc-charliecard-info", "NFC CharlieCard saved-card values and history Info", run_nfc_charliecard_info_case),
    HilCase("nfc-kazan-info", "NFC Kazan saved-card tariff and validity Info", run_nfc_kazan_info_case),
    HilCase("nfc-gallagher-info", "NFC Gallagher saved-card credential Info", run_nfc_gallagher_info_case),
    HilCase("nfc-zolotaya-info", "NFC Zolotaya Korona saved-card balance and history Info", run_nfc_zolotaya_info_case),
    HilCase("nfc-zolotaya-online-info", "NFC Zolotaya Korona Online saved-card tariff Info", run_nfc_zolotaya_online_info_case),
    HilCase("nfc-skylanders-info", "NFC Skylanders saved-card figure name and ID Info", run_nfc_skylanders_info_case),
    HilCase("nfc-disney-infinity-info", "NFC Disney Infinity saved-card UID-key Info", run_nfc_disney_infinity_info_case),
    HilCase("nfc-saflok-info", "NFC Saflok saved-card credential and date Info", run_nfc_saflok_info_case),
    HilCase("nfc-saflok-ulc-info", "NFC Saflok Ultralight C checksum and credential Info", run_nfc_saflok_ulc_info_case),
    HilCase("nfc-clipper-info", "NFC Clipper saved-card summary and ride history Info", run_nfc_clipper_info_case),
    HilCase("nfc-plantain-info", "NFC Plantain purse, refill, and PPK ticket Info", run_nfc_plantain_info_case),
    HilCase("nfc-ventra-info", "NFC Ventra expiry and ordered transaction Info", run_nfc_ventra_info_case),
    HilCase("nfc-troika-info", "NFC Troika Mosgortrans layout Info", run_nfc_troika_info_case),
    HilCase("nfc-social-moscow-info", "NFC Social Moscow identity and transport Info", run_nfc_social_moscow_info_case),
    HilCase("nfc-szppk-info", "NFC SZPPK dual-ticket Info", run_nfc_szppk_info_case),
    HilCase("nfc-mfc-restore-cancel", "NFC MIFARE Classic restore confirmation cancellation", run_nfc_mfc_restore_cancel_case),
    HilCase("nfc-st25tb-restore-cancel", "NFC ST25TB restore confirmation cancellation", run_nfc_st25tb_restore_cancel_case),
    HilCase("nfc-nfcv-restore-cancel", "NFC NFC-V restore confirmation cancellation", run_nfc_nfcv_restore_cancel_case),
    HilCase("nfc-felica-restore-cancel", "NFC FeliCa restore confirmation cancellation", run_nfc_felica_restore_cancel_case),
    HilCase("nfc-felica-emulate-cancel", "NFC FeliCa saved-card SENSF emulation and cancellation", run_nfc_felica_emulate_cancel_case),
    HilCase("nfc-aic-info", "NFC AIC FeliCa vendor and saved-card Info", run_nfc_aic_info_case),
    HilCase("settings-menu-audit", "Recursive Settings menu responsiveness", run_settings_menu_audit),
    HilCase("settings-power-reboot-visual", "Settings Reboot confirmation font and lifecycle", run_settings_power_reboot_visual),
    HilCase("c3-firmware-flash", "C3 firmware flash, boot, and Hapax restoration", run_c3_firmware_flash),
    HilCase("settings-show-keys", "Settings Show Keys lifecycle", run_settings_show_keys),
    HilCase("settings-text-size", "Settings Text Size visual cycle and restoration", run_settings_text_size),
    HilCase("settings-text-scroll", "Settings Text Scroll lifecycle", run_settings_text_scroll),
    HilCase("stm32-sd-update-cancel", "STM32 SD image Flash/Cancel navigation", run_stm32_sd_update_cancel),
    HilCase("esp32-sd-update-cancel", "ESP32 SD image Flash/Cancel navigation", run_esp32_sd_update_cancel),
    HilCase("subghz-cli-rx", "Sub-GHz bounded CLI RX and repeated RPC", run_subghz_cli_rx),
    HilCase("subghz-cli-rx-raw", "Sub-GHz bounded RAW CLI RX and repeated RPC", run_subghz_cli_rx_raw),
    HilCase("subghz-cli-carrier", "Sub-GHz bounded carrier RX and authorized TX", run_subghz_cli_carrier),
    HilCase("subghz-cli-chat", "Sub-GHz packet chat TX and Ctrl+C lifecycle", run_subghz_cli_chat),
    HilCase("subghz-cli-encrypt", "Sub-GHz CLI file encryption and cleanup", run_subghz_cli_encrypt),
    HilCase("subghz-cli-tx", "Sub-GHz Princeton CLI TX and cleanup", run_subghz_cli_tx),
    HilCase("subghz-cli-tx-file", "Sub-GHz saved-key CLI TX and cleanup", run_subghz_cli_tx_file),
    HilCase("subghz-rpc-tx", "Sub-GHz RPC load, press/release, and cleanup", run_subghz_rpc_tx),
    HilCase("rfid-cli", "RFID CLI typed/RAW workflows and cleanup", run_rfid_cli),
    HilCase("rfid-rpc-emulate", "RFID RPC saved-key emulation, write sequencing, and cleanup", run_rfid_rpc_emulate),
    HilCase("nfc-rpc-emulate", "NFC RPC saved-card emulation and cleanup", run_nfc_rpc_emulate),
    HilCase("nfc-rpc-read", "NFC RPC bounded card read and cleanup", run_nfc_rpc_read),
    HilCase("nfc-rpc-apdu", "NFC RPC APDU no-card lifecycle", run_nfc_rpc_apdu),
    HilCase("nfc-cli-field", "NFC CLI field detection and cleanup", run_nfc_cli_field),
    HilCase("nfc-cli-apdu", "NFC CLI ISO-DEP/NFC-V APDU no-card lifecycle", run_nfc_cli_apdu),
    HilCase("nfc-cli-mfu", "NFC MFU CLI block read/write no-card lifecycle", run_nfc_cli_mfu),
    HilCase("nfc-cli-dump", "NFC CLI dump no-card lifecycle and file preservation", run_nfc_cli_dump),
    HilCase("nfc-cli-raw", "NFC-A/B/F/V CLI raw no-card lifecycle", run_nfc_cli_raw),
    HilCase("nfc-cli-scanner", "NFC CLI scanner no-card lifecycle", run_nfc_cli_scanner),
    HilCase("nfc-cli-emulate", "NFC CLI saved-card emulation and cleanup", run_nfc_cli_emulate),
    HilCase("subghz-decode-raw", "Sub-GHz offline RAW CLI decode", run_subghz_decode_raw),
    HilCase("ir-cli-universal", "Infrared universal CLI signal listing and fixture cleanup", run_ir_cli_universal),
    HilCase("ir-cli-universal-tx", "Infrared universal brand CLI TX and cleanup", run_ir_cli_universal_tx),
    HilCase("ir-cli-rx", "Infrared bounded decoded CLI reception and cleanup", run_ir_cli_rx),
    HilCase("ir-cli-decode", "Infrared offline RAW-to-parsed file conversion", run_ir_cli_decode),
    HilCase("ir-custom-move", "Infrared custom-button move and file verification", run_ir_custom_move),
    HilCase("ir-learn-cancel", "Infrared Learn entry/cancel/re-entry", run_ir_learn_cancel),
    HilCase("ir-debug-rx", "Infrared Debug RX entry/BACK/re-entry", run_ir_debug_rx),
    HilCase("ir-cli-tx", "Infrared parsed/RAW CLI TX and legacy TX cleanup", run_ir_cli_tx),
    HilCase("ir-raw-tx", "Infrared saved RAW async TX and cleanup", run_ir_raw_tx),
    HilCase("ir-rpc-tx", "Infrared RPC load, name/index button TX, and cleanup", run_ir_rpc_tx),
    HilCase("esp32-stub-decode", "ESP32 stub decoder on-device known-answer test", run_esp32_stub_decode),
    HilCase("esp32-stub-upload", "ESP32 compressed stub upload and flash-size query", run_esp32_stub_upload),
    HilCase("stm32-ota-catalog", "STM32 Hapax and SiN360 OTA catalog navigation", run_stm32_ota_catalog),
    HilCase("esp32-ota-catalog", "ESP32 Hapax and SiN360 OTA catalog navigation", run_esp32_ota_catalog),
    HilCase("external-game-apps", "External game app launch and exit lifecycle", run_external_game_apps),
    HilCase("music-player-midi", "Music Player MIDI transport and lifecycle", run_music_player_midi),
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
