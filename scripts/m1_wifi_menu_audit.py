#!/usr/bin/env python3
"""Exercise every static WiFi menu destination without retaining ambient screen data."""

from __future__ import annotations

import time
import zlib

import m1_ux_audit
from m1_hil import BUTTONS, HILSkip, M1Hil, connect
from m1_resume import log_pass, resume_targets, should_run


TOP_LEVEL_TARGETS = (
    ("Scan & Connect", (0,)),
    ("Recon/Station Scan", (1, 0)),
    ("Recon/2.4G Survey", (1, 1)),
    ("Recon/Channel Airtime", (1, 2)),
    ("Recon/Deauth Monitor", (1, 3)),
    ("Recon/WPS Auditor", (1, 4)),
    ("Recon/CSI Radar", (1, 5)),
    ("Recon/Signal Monitor", (1, 6)),
    ("Recon/MAC Track", (1, 7)),
    ("Recon/Packet Monitor", (1, 8)),
    ("Recon/Beacon Sniff", (1, 9)),
    ("Recon/Probe Sniff", (1, 10)),
    ("Recon/EAPOL Sniff", (1, 11)),
    ("Recon/Deauth Sniff", (1, 12)),
    ("Recon/Pwnagotchi", (1, 13)),
    ("Recon/SAE / WPA3", (1, 14)),
    ("Wardrive/AP Wardrive", (3, 0)),
    ("Wardrive/Station Wardrive", (3, 1)),
    ("Wardrive/Save APs", (3, 2)),
    ("Wardrive/Load APs", (3, 3)),
    ("Wardrive/Clear APs", (3, 4)),
    ("Wardrive/Load SSIDs", (3, 5)),
    ("Wardrive/Clear SSIDs", (3, 6)),
    ("802.15.4/Zigbee Scan", (4, 0)),
    ("802.15.4/Thread Scan", (4, 1)),
    ("Peer Link/Scan Peers", (5, 0)),
    ("Peer Link/Messages", (5, 1)),
    ("Peer Link/Send Capture/Sub-GHz", (5, 2, 0)),
    ("Peer Link/Send Capture/NFC", (5, 2, 1)),
    ("Peer Link/Send Capture/RFID", (5, 2, 2)),
    ("Peer Link/Send Capture/Infrared", (5, 2, 3)),
    ("Peer Link/Remote Trigger/Request Sub-GHz", (5, 3, 0, 0)),
    ("Peer Link/Remote Trigger/Request Infrared", (5, 3, 0, 1)),
    ("Peer Link/Remote Trigger/Allow Incoming", (5, 3, 1)),
    ("Peer Link/Receive File", (5, 4)),
    ("Peer Link/Tic-Tac-Toe", (5, 5)),
    ("General/View AP Info", (6, 0)),
    ("General/Select APs", (6, 1)),
    ("General/Select STAs", (6, 2)),
    ("General/Join WiFi", (6, 3)),
    ("General/Set MACs", (6, 4)),
    ("General/Set Channel", (6, 5)),
    ("General/Shutdown WiFi", (6, 6)),
    ("General/Set EP SSID", (6, 7)),
    ("General/Select EP HTML", (6, 8)),
    ("General/WiFi Hotspot", (6, 9)),
    ("General/Saved Networks", (6, 10)),
    ("General/Status", (6, 11)),
    ("General/Boot WiFi", (6, 13)),
)

TARGET_ACTIONS = (
    ("Target/Handshake", 2),
    ("Target/Cycle AP", 5),
)

NETSCAN_ACTIONS = (
    ("Net Scan/Ping", 0),
    ("Net Scan/ARP", 1),
    ("Net Scan/SSH", 2),
    ("Net Scan/Telnet", 3),
    ("Net Scan/Ports", 4),
)


def _click(client: M1Hil, name: str, count: int = 1) -> None:
    client.click(BUTTONS[name], count=count)


def _frame(client: M1Hil) -> bytes:
    framebuffer = client.request(0x13, {0x12}, timeout=8)
    if len(framebuffer) != 1024 or len(set(framebuffer)) < 2:
        raise AssertionError("framebuffer is missing or blank")
    return framebuffer


def _title_crc(framebuffer: bytes) -> int:
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(10)
        for x in range(96)
    )
    return zlib.crc32(region)


def _wait_change(client: M1Hil, previous: bytes, timeout_s: float) -> bytes:
    deadline = time.monotonic() + timeout_s
    while True:
        current = _frame(client)
        if current != previous or time.monotonic() >= deadline:
            return current
        time.sleep(0.2)


def _wait_title(client: M1Hil, expected: int, timeout_s: float) -> bytes:
    deadline = time.monotonic() + timeout_s
    while True:
        current = _frame(client)
        if _title_crc(current) == expected:
            return current
        if time.monotonic() >= deadline:
            raise AssertionError("parent title did not render before timeout")
        time.sleep(0.1)


MAIN_MENU_LOGO_CRC = 0x4C70D5D8


def _main_menu_logo_crc(framebuffer: bytes) -> int:
    region = bytes(
        (framebuffer[x + (y // 8) * 128] >> (y % 8)) & 1
        for y in range(24, 40)
        for x in range(48)
    )
    return zlib.crc32(region)


def _main_menu_ready(framebuffer: bytes) -> bool:
    return len(framebuffer) == 1024 and _main_menu_logo_crc(framebuffer) == MAIN_MENU_LOGO_CRC


def _wait_main_menu(client: M1Hil, timeout_s: float = 5.0) -> bytes:
    deadline = time.monotonic() + timeout_s
    while True:
        current = _frame(client)
        if _main_menu_ready(current):
            return current
        if time.monotonic() >= deadline:
            raise AssertionError("main menu did not render before timeout")
        time.sleep(0.1)


def _open_main_menu(client: M1Hil, timeout_s: float = 20.0) -> bytes:
    current = _frame(client)
    if _main_menu_ready(current):
        return current

    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        previous = current
        _click(client, "ok")
        current = _wait_change(client, previous, 4.0)
        if _main_menu_ready(current):
            return current
        time.sleep(0.2)
    raise AssertionError("main menu did not become ready before timeout")


def _open_wifi(client: M1Hil) -> int:
    _open_main_menu(client)
    _click(client, "down", 5)
    _click(client, "ok")
    return _title_crc(_frame(client))


def _reboot_wifi(client: M1Hil) -> M1Hil:
    port = client.port.port
    baud = client.port.baudrate
    try:
        client.request(0x05, timeout=5)
    except (OSError, TimeoutError):
        pass
    client.close()
    fresh = connect(port, baud, timeout=20)
    try:
        _open_wifi(fresh)
    except Exception:
        fresh.close()
        raise
    return fresh


def _move_selection(client: M1Hil, selection: int) -> None:
    for _index in range(selection):
        previous = _frame(client)
        for _attempt in range(2):
            _click(client, "down")
            current = _wait_change(client, previous, 4.0)
            if current != previous:
                break
        else:
            raise AssertionError("selection did not change after bounded DOWN retry")


def _audit_path(client: M1Hil, path: tuple[int, ...], wait_s: float = 5.0,
                ancestor_titles: tuple[int, ...] = (), reentry: bool = True) -> None:
    parent = _frame(client)
    parent_title = _title_crc(parent)
    accepted_titles = (parent_title,) + ancestor_titles

    def exit_to_parent(previous: bytes) -> bytes:
        for _level in range(len(path) + 4):
            if _title_crc(previous) in accepted_titles:
                return previous
            _click(client, "back")
            previous = _wait_change(client, previous, wait_s)
        raise AssertionError("BACK did not return to the parent destination")

    previous = parent
    for selection in path:
        _move_selection(client, selection)
        _click(client, "ok")
        current = _wait_change(client, previous, wait_s)
        if current == previous:
            raise AssertionError("destination did not change after OK")
        previous = current
    m1_ux_audit.observe(previous)
    previous = exit_to_parent(previous)
    if reentry:
        for _selection in path:
            _click(client, "ok")
            current = _wait_change(client, previous, wait_s)
            if current == previous:
                raise AssertionError("re-entry did not change after OK")
            previous = current
    exit_to_parent(previous)


def _audit_toggle_row(client: M1Hil, path: tuple[int, ...]) -> None:
    parent = _frame(client)
    parent_title = _title_crc(parent)
    _click(client, "down", path[0])
    _click(client, "ok")
    general = _wait_change(client, parent, 8.0)
    _click(client, "down", path[1])
    selected = _wait_change(client, general, 5.0)
    if selected == general:
        raise AssertionError("Boot WiFi toggle row did not render")
    m1_ux_audit.observe(selected)
    _click(client, "back")
    _wait_title(client, parent_title, 5.0)


def _select_boot_wifi_row(client: M1Hil, wifi_selection: int = 0,
                          general_selection: int = 0) -> tuple[int, bytes]:
    parent = _frame(client)
    wifi_title = _title_crc(parent)
    _click(client, "down", (6 - wifi_selection) % 7)
    _click(client, "ok")
    general = _wait_change(client, parent, 8.0)
    _click(client, "down", (13 - general_selection) % 14)
    selected = _wait_change(client, general, 5.0)
    if selected == general:
        raise AssertionError("Boot WiFi toggle row did not become selectable")
    return wifi_title, selected


def _header_hint_visible(framebuffer: bytes) -> bool:
    return any(
        framebuffer[x + (y // 8) * 128] & (1 << (y % 8))
        for y in range(10)
        for x in range(80, 126)
    )


def _check_saved_network_hint(client: M1Hil) -> None:
    wifi_title = _open_wifi(client)
    parent = _frame(client)
    _click(client, "down", 6)
    _click(client, "ok")
    general = _wait_change(client, parent, 8.0)
    general_title = _title_crc(general)
    _click(client, "down", 10)
    selected = _wait_change(client, general, 5.0)
    _click(client, "ok")
    saved = _wait_change(client, selected, 8.0)
    if not _header_hint_visible(saved):
        _click(client, "back")
        _wait_title(client, general_title, 5.0)
        _click(client, "back")
        _wait_title(client, wifi_title, 5.0)
        _click(client, "back")
        _wait_main_menu(client, 5.0)
        raise HILSkip("no saved networks; add one to verify the RIGHT=BOOT hint")
    _click(client, "back")
    _wait_title(client, general_title, 5.0)
    _click(client, "back")
    _wait_title(client, wifi_title, 5.0)


def _restore_boot_wifi(port: str, baud: int, original: bytes,
                       changed: bytes | None) -> None:
    last_error = None
    for _attempt in range(2):
        client = None
        try:
            client = connect(port, baud, timeout=20)
            client = _reboot_wifi(client)
            _wifi_title, current = _select_boot_wifi_row(client)
            if current == original:
                return
            if _title_crc(current) != _title_crc(original) or (
                    changed is not None and current != changed):
                raise AssertionError("Boot WiFi state is unrecognized during restoration")
            _click(client, "ok")
            if _wait_change(client, current, 5.0) != original:
                raise AssertionError("Boot WiFi toggle did not restore its original state")
            return
        except (AssertionError, OSError, RuntimeError, TimeoutError, ValueError) as error:
            last_error = error
        finally:
            if client is not None:
                client.close()
    raise AssertionError("could not restore the original Boot WiFi setting") from last_error


def run_boot_autoconnect_toggle(client: M1Hil) -> str:
    _check_saved_network_hint(client)
    wifi_title, original = _select_boot_wifi_row(client, 6, 10)
    general_title = _title_crc(original)
    port, baud = client.port.port, client.port.baudrate
    changed = None
    restore_needed = True
    try:
        _click(client, "ok")
        changed = _wait_change(client, original, 5.0)

        if _title_crc(changed) != general_title:
            changed = None
            try:
                _wait_title(client, general_title, 2.5)
            except AssertionError:
                _click(client, "back")
                _wait_title(client, general_title, 5.0)
            _click(client, "back")
            _wait_title(client, wifi_title, 5.0)
            _click(client, "back")
            _wait_main_menu(client, 5.0)
            raise HILSkip("no primary saved network; select one in Saved Networks first")

        if changed == original:
            changed = None
            raise AssertionError("Boot WiFi toggle did not change its visible state")

        client = _reboot_wifi(client)
        _wifi_title, persisted = _select_boot_wifi_row(client)
        if persisted != changed:
            raise AssertionError("Boot WiFi toggle state did not persist across reboot")
        _click(client, "ok")
        restored = _wait_change(client, persisted, 5.0)
        if restored != original:
            raise AssertionError("Boot WiFi toggle did not restore its original state")
        restore_needed = False
        _click(client, "back")
        _wait_title(client, wifi_title, 5.0)
        _click(client, "back")
        _wait_main_menu(client, 5.0)
    finally:
        try:
            client.close()
        finally:
            if restore_needed:
                _restore_boot_wifi(port, baud, original, changed)
    return "toggle changed, persisted across reboot, and original state restored"


def _select_target(client: M1Hil, wifi_title: int) -> int | None:
    before = _frame(client)
    _click(client, "ok")
    scan_result = _wait_change(client, before, 12.0)
    _click(client, "ok")
    target = _wait_change(client, scan_result, 4.0)
    target_title = _title_crc(target)
    return None if target_title == wifi_title else target_title


def _audit_cycle_ap(client: M1Hil) -> None:
    _move_selection(client, 5)
    before = _frame(client)
    _click(client, "ok")
    after = _wait_change(client, before, 8.0)
    m1_ux_audit.observe(after)
    client.info()


def _run_target_actions(client: M1Hil) -> tuple[M1Hil, list[str]]:
    client = _reboot_wifi(client)
    wifi_title = _title_crc(_frame(client))
    if _select_target(client, wifi_title) is None:
        return client, ["Target actions (no AP available)"]

    for label, selection in resume_targets(TARGET_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client = _reboot_wifi(client)
        wifi_title = _title_crc(_frame(client))
        if _select_target(client, wifi_title) is None:
            raise AssertionError("AP target disappeared during the audit")
        if label == "Target/Cycle AP":
            _audit_cycle_ap(client)
        else:
            _audit_path(client, (selection,), 8.0,
                        ancestor_titles=(wifi_title,), reentry=False)
        log_pass(label)
    return client, []


def _connect_saved(client: M1Hil) -> int | None:
    wifi_title = _title_crc(_frame(client))
    _click(client, "down", 6)
    _click(client, "ok")
    general_title = _title_crc(_frame(client))
    _click(client, "down", 10)
    _click(client, "ok")
    saved = _wait_change(client, _frame(client), 4.0)
    saved_title = _title_crc(saved)
    _click(client, "ok")
    connected = _wait_change(client, saved, 25.0)
    connected_title = _title_crc(connected)
    if connected_title in (saved_title, general_title, wifi_title):
        return None
    return connected_title


def _run_connected_actions(client: M1Hil) -> tuple[M1Hil, list[str]]:
    client = _reboot_wifi(client)
    if _connect_saved(client) is None:
        return client, ["Connected Status and Net Scan (no saved connection available)"]

    if should_run("Connected/Status"):
        print("RUN  Connected/Status", flush=True)
        _audit_path(client, (0,), reentry=False)
        log_pass("Connected/Status")

    for label, selection in resume_targets(NETSCAN_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client = _reboot_wifi(client)
        wifi_title = _title_crc(_frame(client))
        connected_title = _connect_saved(client)
        if connected_title is None:
            raise AssertionError("saved connection disappeared during the audit")
        _click(client, "down")
        _click(client, "ok")
        _audit_path(client, (selection,), 8.0,
                    ancestor_titles=(connected_title, wifi_title), reentry=False)
        log_pass(label)

    if should_run("Connected/Disconnect"):
        print("RUN  Connected/Disconnect", flush=True)
        client = _reboot_wifi(client)
        wifi_title = _title_crc(_frame(client))
        if _connect_saved(client) is None:
            raise AssertionError("saved connection disappeared before disconnect")
        _audit_path(client, (2,), ancestor_titles=(wifi_title,), reentry=False)
        log_pass("Connected/Disconnect")
    return client, []


def _audit_send_capture(client: M1Hil, category: int) -> tuple[M1Hil, bool]:
    root = _frame(client)
    _click(client, "down", 5)
    _click(client, "ok")
    peer = _wait_change(client, root, 8.0)
    if peer == root:
        raise AssertionError("Peer Link did not open")
    _click(client, "down", 2)
    _click(client, "ok")
    picker = _wait_change(client, peer, 8.0)
    if picker == peer:
        raise AssertionError("Send Capture picker did not open")
    m1_ux_audit.observe(picker)
    _click(client, "down", category)
    _click(client, "ok")
    progress = _wait_change(client, picker, 8.0)
    if progress == picker:
        _click(client, "back")
        return client, False
    _click(client, "back")
    _wait_change(client, progress, 8.0)
    _click(client, "back")
    return client, True


def run(client: M1Hil) -> str:
    skipped: list[str] = [
        "Peer Link pairing (requires peer)",
        "Attacks and 802.15.4 Flood (RF transmission)",
        "Target Connect/Deauth/Beacon/PMKID (RF transmission)",
    ]
    try:
        for label, path in resume_targets(TOP_LEVEL_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_wifi(client)
            if label == "General/Boot WiFi":
                _audit_toggle_row(client, path)
            elif label.startswith("Peer Link/Send Capture/"):
                client, started = _audit_send_capture(client, path[-1])
                if not started:
                    skipped.append(f"{label} (no selected peer or shareable file)")
                    continue
            else:
                _audit_path(client, path, 8.0)
            log_pass(label)

        client, target_skipped = _run_target_actions(client)
        skipped.extend(target_skipped)
        client, connected_skipped = _run_connected_actions(client)
        skipped.extend(connected_skipped)

        if should_run("General/Disconnect"):
            print("RUN  General/Disconnect", flush=True)
            client = _reboot_wifi(client)
            _audit_path(client, (6, 12), 8.0, reentry=False)
            log_pass("General/Disconnect")
        _frame(client)
    finally:
        client.close()

    completed = len(TOP_LEVEL_TARGETS) + 1
    if not any(item.startswith("Target actions") for item in skipped):
        completed += len(TARGET_ACTIONS)
    if not any(item.startswith("Connected Status") for item in skipped):
        completed += 2 + len(NETSCAN_ACTIONS)
    summary = f"{completed} destinations responsive"
    if skipped:
        summary += f"; skipped: {', '.join(skipped)}"
    return summary
