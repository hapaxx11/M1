#!/usr/bin/env python3
"""Verify animated long filenames and Text Scroll persistence on one M1."""

from __future__ import annotations

import struct
import time
import zlib

from m1_hil import M1Hil
from m1_settings_menu_audit import _open_lcd_row, _reboot_settings
from m1_wifi_menu_audit import _click, _frame, _wait_change


TEXT_SCROLL_FILENAMES = (
    b"/zzzzzz_hil_prefix_alpha_tail.txt",
    b"/zzzzzz_hil_prefix_omega_tail.txt",
)
OMEGA_SUFFIX_ROW_CRCS = (0x99659191,)
SMALL_TEXT_SIZE_ROW_CRC = 0xB7304401


def _selected_row(frame: bytes) -> bytes:
    if len(frame) != 1024:
        raise AssertionError("framebuffer is missing or invalid")
    row = bytearray(frame)
    row[:6 * 128] = b"\0" * (6 * 128)
    for x in range(128):
        row[6 * 128 + x] &= 0xF0
    return bytes(row)


def _selected_row_crc(frame: bytes) -> int:
    return zlib.crc32(_selected_row(frame))


def _write_file(client: M1Hil, path: bytes) -> None:
    client.request(0x34, payload=struct.pack("<I", 1) + path, timeout=30)
    client.request(0x35, payload=struct.pack("<I", 0) + b"x", timeout=30)
    client.request(0x36, timeout=30)


def _delete_fixture(client: M1Hil) -> None:
    for path in TEXT_SCROLL_FILENAMES:
        try:
            client.request(0x37, payload=path, timeout=15)
        except (OSError, RuntimeError, TimeoutError):
            pass


def _browser_frame(client: M1Hil) -> bytes:
    frame = client.request(0x13, {0x12}, timeout=30)
    if len(frame) != 1024 or len(set(frame)) < 2:
        raise AssertionError("browser framebuffer is missing or blank")
    return frame


def _wait_browser_change(client: M1Hil, previous: bytes, timeout_s: float) -> bytes:
    deadline = time.monotonic() + timeout_s
    while True:
        current = _browser_frame(client)
        if current != previous or time.monotonic() >= deadline:
            return current
        time.sleep(0.2)


def _open_storage_browser(client: M1Hil) -> bytes:
    current = _browser_frame(client)
    _click(client, "down", 2)
    _click(client, "ok")
    current = _wait_browser_change(client, current, 10.0)
    previous = current
    _click(client, "down")
    current = _wait_browser_change(client, previous, 10.0)
    if current == previous:
        raise AssertionError("Explore SD Card was not selected")
    previous = current
    _click(client, "ok")
    current = _wait_browser_change(client, previous, 20.0)
    if current == previous:
        raise AssertionError("Storage file browser did not open")
    return current


def _wait_for_suffix(client: M1Hil, timeout_s: float = 20.0) -> int:
    deadline = time.monotonic() + timeout_s
    frames = []
    while time.monotonic() < deadline:
        frame = client.request(0x13, {0x12}, timeout=30)
        frames.append(frame)
        if _selected_row_crc(frame) in OMEGA_SUFFIX_ROW_CRCS:
            unique = len(set(frames))
            if unique < 4:
                raise AssertionError("suffix appeared without a changing animation")
            return unique
        time.sleep(0.35)
    raise AssertionError("animated filename did not reveal the expected suffix")


def _verify_animation(client: M1Hil) -> tuple[M1Hil, int]:
    client = _reboot_settings(client)
    for path in TEXT_SCROLL_FILENAMES:
        _write_file(client, path)
    print("RUN  Long-name fixture browser", flush=True)
    _open_storage_browser(client)
    _click(client, "up")
    print("RUN  Long-name suffix frames", flush=True)
    return client, _wait_for_suffix(client)


def _verify_persistence(client: M1Hil, original_crc: int) -> M1Hil:
    client = _reboot_settings(client)
    original = _open_lcd_row(client, 13)
    if _selected_row_crc(original) != original_crc:
        raise AssertionError("Text Scroll preference changed before persistence check")

    _click(client, "right")
    changed = _wait_change(client, original, 4.0)
    changed_crc = _selected_row_crc(changed)
    if changed_crc == original_crc:
        raise AssertionError("Text Scroll preference did not change")
    _click(client, "back")

    client = _reboot_settings(client)
    persisted = _open_lcd_row(client, 13)
    if _selected_row_crc(persisted) != changed_crc:
        raise AssertionError("Text Scroll preference did not survive reboot")

    _click(client, "left")
    restored = _wait_change(client, persisted, 4.0)
    if _selected_row_crc(restored) != original_crc:
        raise AssertionError("Text Scroll preference was not restored")
    _click(client, "back")
    return client


def _restore_preference(client: M1Hil, original_crc: int) -> M1Hil:
    client = _reboot_settings(client)
    current = _open_lcd_row(client, 13)
    if _selected_row_crc(current) != original_crc:
        _click(client, "left")
        restored = _wait_change(client, current, 4.0)
        if _selected_row_crc(restored) != original_crc:
            raise AssertionError("Text Scroll cleanup did not restore preference")
    _click(client, "back")
    return client


def _set_text_size(client: M1Hil, target_crc: int) -> M1Hil:
    client = _reboot_settings(client)
    current = _open_lcd_row(client, 7)
    for _ in range(4):
        if _selected_row_crc(current) == target_crc:
            _click(client, "back")
            return client
        _click(client, "right")
        changed = _wait_change(client, current, 4.0)
        current = _wait_change(client, changed, 0.5)
    raise AssertionError("Text Size did not reach the requested value")


def run(client: M1Hil) -> str:
    client = _reboot_settings(client)
    original_size = _open_lcd_row(client, 7)
    original_size_crc = _selected_row_crc(original_size)
    client = _set_text_size(client, SMALL_TEXT_SIZE_ROW_CRC)
    client = _reboot_settings(client)
    original = _open_lcd_row(client, 13)
    original_crc = _selected_row_crc(original)
    _click(client, "back")

    try:
        print("RUN  Text Scroll animation and suffix", flush=True)
        client, unique = _verify_animation(client)
        print("RUN  Text Scroll reboot persistence", flush=True)
        client = _verify_persistence(client, original_crc)
    finally:
        _delete_fixture(client)
        client = _restore_preference(client, original_crc)
        client = _set_text_size(client, original_size_crc)

    return (f"Text Scroll toggle, {unique} animation frames, suffix, and "
            "reboot persistence passed")
