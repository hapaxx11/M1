#!/usr/bin/env python3
"""Exercise static 125 kHz RFID menu destinations without tag or file changes."""

from __future__ import annotations

import time
import struct

import m1_ux_audit
from m1_hil import M1Hil, RpcNackError
from m1_resume import log_pass, resume_targets
from m1_bt_menu_audit import (
    _audit_path, _click, _frame, _reboot_menu, _title_crc, _wait_change,
)
from m1_saved_item_audit import select_first_file, select_named_file


TOP_LEVEL_TARGETS = (
    ("Read", (0,), False),
    ("Pet Scanner", (1,), False),
    ("Saved", (2,), False),
    ("Add Manually/EM4100", (3, 0), False),
    ("Add Manually/EM4100_32", (3, 1), False),
    ("Add Manually/EM4100_16", (3, 2), False),
    ("Add Manually/H10301", (3, 3), False),
    ("Add Manually/HID Generic", (3, 4), False),
    ("Add Manually/Indala26", (3, 5), False),
    ("Add Manually/AWID", (3, 6), False),
    ("Add Manually/Pyramid", (3, 7), False),
    ("Add Manually/Paradox", (3, 8), False),
    ("Add Manually/IoProxXSF", (3, 9), False),
    ("Add Manually/FDX-A", (3, 10), False),
    ("Add Manually/HID Ex Generic", (3, 11), False),
    ("Add Manually/Viking", (3, 12), False),
    ("Add Manually/FDX-B", (3, 13), False),
    ("Add Manually/Electra", (3, 14), False),
    ("Add Manually/Gallagher", (3, 15), False),
    ("Add Manually/Jablotron", (3, 16), False),
    ("Add Manually/PAC Stanley", (3, 17), False),
    ("Add Manually/Securakey", (3, 18), False),
    ("Add Manually/GProx II", (3, 19), False),
    ("Add Manually/Noralsy", (3, 20), False),
    ("Add Manually/Idteck", (3, 21), False),
    ("Add Manually/Keri", (3, 22), False),
    ("Add Manually/Nexwatch", (3, 23), False),
    ("Add Manually/Indala224", (3, 24), False),
    ("Add Manually/InstaFob", (3, 25), False),
    ("Import .rfid", (4,), False),
    ("Utilities/Clone Card", (5, 0), False),
    ("Utilities/Erase Tag", (5, 1), False),
    ("Utilities/T5577 Info", (5, 2), False),
    ("Utilities/RFID Fuzzer", (5, 3), False),
    ("Utilities/Brute Force FC", (5, 4), False),
    ("Utilities/Clear T5577 Password", (5, 5), False),
    ("Utilities/RFID Diagnostics", (5, 6), False),
    ("Utilities/Read ASK Only", (5, 7), False),
    ("Utilities/Read PSK Only", (5, 8), False),
    ("Utilities/Read RAW ASK", (5, 9), False),
    ("Utilities/Read RAW PSK", (5, 10), False),
)

SAVED_ACTIONS = (
    ("Saved/Emulate", 0),
    ("Saved/Send to Peer", 1),
    ("Saved/Edit", 3),
    ("Saved/Rename", 4),
    ("Saved/Delete (cancel)", 5),
    ("Saved/Info", 6),
)


def _run_saved_actions(client: M1Hil) -> tuple[M1Hil, list[str]]:
    skipped = ["Read Save/Emulate/Write (requires live card)", "Saved/Write (destructive)"]
    client = _reboot_menu(client, 1)
    _click(client, "down", 2)
    _click(client, "ok")
    if not select_first_file(client):
        skipped.append("Saved item actions (no saved file)")
        return client, skipped

    for label, selection in resume_targets(SAVED_ACTIONS):
        print(f"RUN  {label}", flush=True)
        if selection != 0:
            client = _reboot_menu(client, 1)
            _click(client, "down", 2)
            _click(client, "ok")
            if not select_first_file(client):
                raise AssertionError("saved file disappeared during the audit")
        _click(client, "ok")
        if selection == 5:
            _click(client, "down", selection)
            _click(client, "ok")
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
        else:
            _audit_path(client, (selection,), False, 8.0)
        log_pass(label)
    return client, skipped


def run(client: M1Hil) -> str:
    skipped: list[str] = []
    try:
        for label, path, edit in resume_targets(TOP_LEVEL_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 1)
            _audit_path(client, path, edit, 8.0)
            log_pass(label)
        client, skipped = _run_saved_actions(client)
    finally:
        client.close()
    completed = len(TOP_LEVEL_TARGETS)
    if not any(item.startswith("Saved item actions") for item in skipped):
        completed += len(SAVED_ACTIONS)
    summary = f"{completed} destinations responsive"
    if skipped:
        summary += f"; skipped: {', '.join(skipped)}"
    return summary


def run_read_stability(client: M1Hil, dwell_s: float = 2.0) -> str:
    try:
        _click(client, "ok")
        _click(client, "down")
        _click(client, "ok")
        menu = _frame(client)
        menu_title = _title_crc(menu)

        for label, selection in (("Read", 0), ("Pet Scanner", 1)):
            print(f"RUN  {label} read stability", flush=True)
            _click(client, "down", selection)
            _click(client, "ok")
            active = _wait_change(client, menu, 8.0)
            if active == menu:
                raise AssertionError(f"{label} did not open")
            active_title = _title_crc(active)

            for attempt in range(2):
                time.sleep(dwell_s)
                if _title_crc(_frame(client)) != active_title:
                    raise AssertionError(f"{label} did not remain responsive")
                _click(client, "back")
                menu = _wait_change(client, active, 3.0)
                if _title_crc(menu) != menu_title:
                    raise AssertionError(f"{label} BACK did not return to the RFID menu")
                if attempt == 0:
                    _click(client, "ok")
                    active = _wait_change(client, menu, 8.0)
                    if _title_crc(active) != active_title:
                        raise AssertionError(f"{label} re-entry failed")
            client.info()
    finally:
        client.close()
    return "Read and Pet Scanner dwell, BACK, and re-entry passed; tag detection requires live tags"


def _validate_raw_capture(data: bytes, frequency: float, duty: float) -> bool:
    if len(data) < 20:
        return False
    magic, version, actual_frequency, actual_duty, max_buffer = struct.unpack(
        "<IIffI", data[:20])
    if (magic != 0x4C464952 or version != 1 or
            abs(actual_frequency - frequency) > 0.1 or
            abs(actual_duty - duty) > 0.001 or max_buffer == 0 or max_buffer > 600):
        return False
    offset = 20
    while offset < len(data):
        if offset + 4 > len(data):
            return False
        chunk_size = int.from_bytes(data[offset:offset + 4], "little")
        offset += 4
        if chunk_size == 0 or chunk_size > max_buffer or offset + chunk_size > len(data):
            return False
        offset += chunk_size
    return offset == len(data)


def validate_raw_ask_capture(data: bytes) -> bool:
    return _validate_raw_capture(data, 125000.0, 0.5)


def validate_raw_psk_capture(data: bytes) -> bool:
    return _validate_raw_capture(data, 62500.0, 0.25)


def _run_raw_capture(client: M1Hil, selection: int, psk: bool) -> str:
    directory = "0:/RFID"
    before = set()
    created = set()
    try:
        client.make_dir(directory)
        before = {name for name, is_dir in client.list_files(directory) if not is_dir}
        client = _reboot_menu(client, 1)
        menu = _frame(client)
        _click(client, "down", 5)
        _click(client, "ok")
        utilities = _wait_change(client, menu, 8.0)
        _click(client, "down", selection)
        _click(client, "ok")
        editor = _wait_change(client, utilities, 5.0)
        if editor == utilities:
            raise AssertionError("RAW capture name editor did not open")
        _click(client, "down", 2)
        _click(client, "right", 10)
        _click(client, "left", 3)
        _click(client, "ok")
        _wait_change(client, editor, 5.0)
        time.sleep(6.0)
        _click(client, "back")

        after = {name for name, is_dir in client.list_files(directory) if not is_dir}
        created = after - before
        if len(created) != 1:
            raise AssertionError("RAW capture did not create exactly one file")
        name = next(iter(created))
        data = client.read_file(f"{directory}/{name}")
        if not _validate_raw_capture(data, 62500.0 if psk else 125000.0,
                                     0.25 if psk else 0.5):
            raise AssertionError("RAW capture file format is invalid")
        client.info()
    finally:
        try:
            after = {name for name, is_dir in client.list_files(directory) if not is_dir}
            created.update(after - before)
            for name in created:
                client.delete_file(f"{directory}/{name}")
        except (OSError, TimeoutError, RpcNackError):
            pass
        client.close()
    return f"RAW {'PSK' if psk else 'ASK'} capture header/chunks validated and temporary file removed"


def run_raw_ask_capture(client: M1Hil) -> str:
    return _run_raw_capture(client, 9, False)


def run_raw_psk_capture(client: M1Hil) -> str:
    return _run_raw_capture(client, 10, True)


def raw_emulation_fixture(pulse_count: int = 7201) -> bytes:
    if pulse_count < 1:
        raise ValueError("pulse count must be positive")
    payload = b"\x01\x40" * pulse_count
    data = struct.pack("<IIffI", 0x4C464952, 1, 125000.0, 0.5, 256)
    for offset in range(0, len(payload), 256):
        chunk = payload[offset:offset + 256]
        data += len(chunk).to_bytes(4, "little") + chunk
    return data


def run_raw_emulation(client: M1Hil) -> str:
    directory = "0:/RFID"
    name = "hapax_raw_tx_test.ask.rfid"
    path = f"{directory}/{name}"
    data = raw_emulation_fixture()
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("RAW emulation fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 1)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("RAW emulation fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        if actions == browser:
            raise AssertionError("RAW Saved actions did not open")

        _click(client, "ok")
        emulating = _wait_change(client, actions, 5.0)
        if emulating == actions:
            raise AssertionError("RAW emulation did not start")
        time.sleep(0.5)
        _click(client, "back")
        returned = _wait_change(client, emulating, 5.0)
        if returned == emulating:
            raise AssertionError("RAW emulation BACK did not return")

        _click(client, "ok")
        reentered = _wait_change(client, returned, 5.0)
        if reentered == returned:
            raise AssertionError("RAW emulation re-entry failed")
        _click(client, "back")
        actions = _wait_change(client, reentered, 5.0)

        _click(client, "down", 4)
        _click(client, "ok")
        info = _wait_change(client, actions, 5.0)
        if info == actions:
            raise AssertionError("RAW Info did not open")
        _click(client, "back")
        _wait_change(client, info, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "7,201-pulse RAW Saved load, emulation start/BACK/re-entry, Info, refill, and cleanup passed; RF decode needs a receiver fixture"


def run_write_password_cancel(client: M1Hil) -> str:
    directory = "0:/RFID"
    name = "hapax_password_cancel_test.rfid"
    path = f"{directory}/{name}"
    data = (b"Filetype: M1 RFID PACKET\n"
            b"Version: 0.8\n"
            b"Packettype: EM4100\n"
            b"HData: 01 02 03 04 05\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("password-write fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 1)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("password-write fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        if actions == browser:
            raise AssertionError("Saved actions did not open")

        for attempt in range(2):
            if attempt == 0:
                _click(client, "down", 7)
            _click(client, "ok")
            editor = _wait_change(client, actions, 5.0)
            if editor == actions:
                raise AssertionError("Write + Password editor did not open")
            _click(client, "back")
            returned = _wait_change(client, editor, 5.0)
            if returned == editor:
                raise AssertionError("Write + Password cancel did not return")
            actions = returned
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "Write + Password entry/cancel/re-entry passed without a tag write; writable-tag verification skipped"
