#!/usr/bin/env python3
"""Exercise Settings menus without destructive update, format, or power-off actions."""

from __future__ import annotations

import zlib

import m1_ux_audit
from m1_hil import M1Hil, connect
from m1_resume import log_pass, resume_targets
from m1_bt_menu_audit import (
    _audit_path, _click, _frame, _open_settings_menu, _reboot_settings, _title_crc,
)
from m1_wifi_menu_audit import _wait_change, _wait_title, _open_main_menu


TOP_LEVEL_TARGETS = (
    ("Dashboard", (0,), False),
    ("LCD/Brightness", (1, 0), False),
    ("LCD/Buzzer", (1, 1), False),
    ("LCD/LED Notify", (1, 2), False),
    ("LCD/LED Color", (1, 3), False),
    ("LCD/Secondary Color", (1, 4), False),
    ("LCD/Orientation", (1, 5), False),
    ("LCD/Sleep After", (1, 6), False),
    ("LCD/Text Size", (1, 7), False),
    ("LCD/Dark Mode", (1, 8), False),
    ("LCD/Local TZ", (1, 9), False),
    ("LCD/RGB Backlight", (1, 10), False),
    ("LCD/External IR", (1, 11), False),
    ("LCD/Show Keys", (1, 12), False),
    ("LCD/Text Scroll", (1, 13), False),
    ("Storage/About SD Card", (2, 0), False),
    ("Storage/Explore SD Card", (2, 1), False),
    ("Storage/Mount SD Card", (2, 2), False),
    ("Storage/Unmount SD Card", (2, 3), False),
    ("Power/Battery Info", (3, 0), False),
    ("Power/Reboot", (3, 1), False),
    ("Firmware Update/Image File", (4, 0), False),
    ("Firmware Update/Download", (4, 3), False),
    ("ESP32 Update/Image File", (5, 0), False),
    ("ESP32 Update/Start Address", (5, 1), False),
    ("ESP32 Update/Download", (5, 3), False),
    ("ESP32 Update/Check Info", (5, 5), False),
    ("Bluetooth Direct", (6,), False),
)

SKIPPED_DESTRUCTIVE = (
    "Storage/Format SD Card",
    "Power/Power Off",
    "Firmware Update/Start",
    "Firmware Update/Swap Banks",
    "ESP32 Update/Firmware Update",
    "ESP32 Update/Backup Flash",
    "LCD/External IR TX self-test (RF transmission)",
)


def _open_settings(client: M1Hil) -> None:
    _click(client, "ok")
    _open_settings_menu(client)


POWER_REBOOT_TEXT_CRC = 0x80E74AAE


def _check_power_reboot_font(frame: bytes) -> None:
    actual = zlib.crc32(frame[5 * 128:7 * 128])
    if actual != POWER_REBOOT_TEXT_CRC:
        raise AssertionError(f"Reboot font region changed unexpectedly: {actual:08X}")


def _audit_power_reboot(client: M1Hil, open_main: bool = True) -> M1Hil:
    client = _reboot_settings(client)
    port = client.port.port
    baud = client.port.baudrate
    before = _frame(client)
    _click(client, "down", 3)
    _click(client, "ok")
    _click(client, "down")
    _click(client, "ok")
    confirmation = _wait_change(client, before, 4.0)
    m1_ux_audit.observe(confirmation)
    _check_power_reboot_font(confirmation)
    try:
        _click(client, "right")
    except (OSError, RuntimeError, TimeoutError, ValueError):
        pass
    client.close()
    fresh = connect(port, baud, timeout=20)
    if open_main:
        try:
            _open_main_menu(fresh)
        except (OSError, RuntimeError, TimeoutError, ValueError):
            fresh.close()
            fresh = connect(port, baud, timeout=20)
            _open_main_menu(fresh)
    return fresh


def _open_lcd_row(client: M1Hil, selection: int) -> bytes:
    _click(client, "down")
    _click(client, "ok")
    previous = _frame(client)
    m1_ux_audit.observe(previous)
    if selection == 12:
        _click(client, "up", 2)
        current = _wait_change(client, previous, 4.0)
        if current == previous:
            raise AssertionError("Show Keys row navigation did not change")
        previous = current
    else:
        for _index in range(selection):
            print(f"RUN  LCD row {_index + 1}/{selection}", flush=True)
            _click(client, "down")
            current = _wait_change(client, previous, 4.0)
            if current == previous:
                raise AssertionError("LCD row navigation did not change")
            previous = current
    return previous


def _audit_lcd_row(client: M1Hil, selection: int) -> None:
    expected_title = _title_crc(_frame(client))
    previous = _open_lcd_row(client, selection)
    if selection in (12, 13):
        label = "Show Keys" if selection == 12 else "Text Scroll"
        _click(client, "right")
        changed = _wait_change(client, previous, 4.0)
        if changed == previous:
            raise AssertionError(f"{label} did not change")
        _click(client, "left")
        restored = _wait_change(client, changed, 4.0)
        if restored != previous:
            raise AssertionError(f"{label} was not restored")
        _frame(client)
    _click(client, "back")
    if selection == 12:
        client.info()
    else:
        _wait_title(client, expected_title, 4.0)


def _audit_color_editor(client: M1Hil, selection: int) -> None:
    expected_title = _title_crc(_frame(client))
    _click(client, "down")
    _click(client, "ok")
    previous = _frame(client)
    for _index in range(selection):
        _click(client, "down")
        current = _wait_change(client, previous, 4.0)
        if current == previous:
            raise AssertionError("LCD row navigation did not change")
        previous = current

    _click(client, "ok")
    editor = _wait_change(client, previous, 8.0)
    if editor == previous:
        raise AssertionError("color editor did not open")
    m1_ux_audit.observe(editor)

    _click(client, "back")
    cancelled = _wait_change(client, editor, 8.0)
    if cancelled == editor:
        raise AssertionError("color editor did not close")
    _click(client, "back")
    _wait_title(client, expected_title, 8.0)


MEDIUM_TEXT_SIZE_ROW_CRC = 0x0E86CD7E


def _verify_medium_label_animation(client: M1Hil, current: bytes,
                                   expected_title: int) -> bytes:
    _click(client, "back")
    settings = _wait_title(client, expected_title, 4.0)
    scrolled = _wait_change(client, settings, 4.0)
    if scrolled == settings:
        raise AssertionError("selected Medium Settings label did not scroll")
    m1_ux_audit.observe(settings)
    m1_ux_audit.observe(scrolled)
    _click(client, "ok")
    current = _wait_change(client, scrolled, 4.0)
    for _ in range(7):
        _click(client, "down")
        current = _wait_change(client, current, 4.0)
    return current


def run_text_size(client: M1Hil) -> str:
    from m1_text_scroll_audit import _selected_row_crc

    client = _reboot_settings(client)
    expected_title = _title_crc(_frame(client))
    original = _open_lcd_row(client, 7)
    animation_checked = False
    _click(client, "right")
    first = _wait_change(client, original, 4.0)
    if first == original:
        raise AssertionError("Text Size did not change")
    if _selected_row_crc(first) == MEDIUM_TEXT_SIZE_ROW_CRC:
        first = _verify_medium_label_animation(client, first, expected_title)
        animation_checked = True

    _click(client, "right")
    second = _wait_change(client, first, 4.0)
    if second == first or second == original:
        raise AssertionError("Text Size did not reach a distinct setting")
    if _selected_row_crc(second) == MEDIUM_TEXT_SIZE_ROW_CRC:
        second = _verify_medium_label_animation(client, second, expected_title)
        animation_checked = True

    _click(client, "right")
    restored = _wait_change(client, second, 4.0)
    if restored != original:
        raise AssertionError("Text Size was not restored")
    if _selected_row_crc(restored) == MEDIUM_TEXT_SIZE_ROW_CRC and not animation_checked:
        restored = _verify_medium_label_animation(client, restored, expected_title)
        animation_checked = True
    if not animation_checked:
        raise AssertionError("Text Size cycle did not identify Medium")
    _click(client, "back")
    _wait_title(client, expected_title, 4.0)
    client.info()
    return "Text Size cycle, selected-label animation, restoration, and RPC passed"


def run(client: M1Hil) -> str:
    try:
        for label, path, edit in resume_targets(TOP_LEVEL_TARGETS):
            print(f"RUN  {label}", flush=True)
            if label == "Power/Reboot":
                client = _audit_power_reboot(client)
            else:
                client = _reboot_settings(client)
                if path[0] == 1 and path[1] in (3, 4):
                    _audit_color_editor(client, path[1])
                elif path[0] == 1 and path[1] != 10:
                    _audit_lcd_row(client, path[1])
                else:
                    _audit_path(client, path, edit, 8.0,
                                reentry=(path[0] != 1 and path != (5, 1)))
            log_pass(label)

        client = _reboot_settings(client)
        _audit_path(client, (6,), False, 8.0)
        _frame(client)
    finally:
        client.close()
    summary = f"{len(TOP_LEVEL_TARGETS)} destinations responsive"
    if SKIPPED_DESTRUCTIVE:
        summary += f"; skipped: {', '.join(SKIPPED_DESTRUCTIVE)}"
    return summary
