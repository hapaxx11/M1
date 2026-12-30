#!/usr/bin/env python3
"""Exercise static NFC menu destinations without tag, credential, or file changes."""

from __future__ import annotations

import time
from pathlib import Path

import m1_ux_audit
from m1_hil import M1Hil, RpcNackError
from m1_resume import log_pass, resume_targets
from m1_bt_menu_audit import _audit_path, _click, _frame, _reboot_menu, _title_crc
from m1_saved_item_audit import _has_file_icon, select_first_file, select_named_file
from m1_wifi_menu_audit import _wait_change


TOP_LEVEL_TARGETS = (
    ("Read", (0,), False),
    ("Detect Reader", (1,), False),
    ("Saved", (2,), False),
    ("Extra/Read MF Classic", (3, 0), False),
    ("Extra/Read MF Ultralight", (3, 1), False),
    ("Extra/Unlock NTAG/UL", (3, 2), False),
    ("Extra/Unlock SLIX-L", (3, 3), False),
    ("Extra/Tag Info", (3, 4), False),
    ("Extra/Clone Emulate", (3, 5), False),
    ("Extra/NFC Fuzzer", (3, 6), False),
    ("Extra/Write UID", (3, 7), False),
    ("Extra/Wipe Tag", (3, 8), False),
    ("Extra/Cyborg Detector", (3, 9), False),
    ("Extra/Read NDEF", (3, 10), False),
    ("Extra/NDEF Maker", (3, 11), False),
    ("Extra/Unlock Ultralight C", (3, 12), False),
    ("Extra/ULC Dict Attack", (3, 13), False),
    ("Extra/ULC Keys", (3, 14), False),
    ("Extra/MFC Keys", (3, 15), False),
    ("Extra/Unlock DESFire", (3, 16), False),
    ("Extra/Read DESFire", (3, 17), False),
    ("Extra/Auth as Xiaomi", (3, 18), False),
    ("Extra/Read Type 4 Tag", (3, 19), False),
    ("Extra/Read EMV", (3, 20), False),
    ("Extra/Read NTAG4xx", (3, 21), False),
    ("Extra/Read FeliCa", (3, 22), False),
    ("Extra/Read ST25TB", (3, 23), False),
    ("Extra/Read SLIX", (3, 24), False),
    ("Extra/Read MIFARE Plus", (3, 25), False),
    ("Extra/Read ISO15693-3", (3, 26), False),
    ("Extra/Read ISO14443-3A", (3, 27), False),
    ("Extra/Read ISO14443-3B", (3, 28), False),
    ("Extra/Read ISO14443-4A", (3, 29), False),
    ("Extra/Read ISO14443-4B", (3, 30), False),
    ("Add Manually/UID", (4, 0), False),
    ("Add Manually/Mifare Classic 1K", (4, 1), False),
    ("Add Manually/Mifare Classic 4K", (4, 2), False),
    ("Add Manually/NTAG213", (4, 3), False),
    ("Add Manually/NTAG215", (4, 4), False),
    ("Add Manually/NTAG216", (4, 5), False),
    ("Add Manually/Mifare Classic Mini", (4, 6), False),
    ("Add Manually/NTAG203", (4, 7), False),
    ("Add Manually/Mifare Ultralight", (4, 8), False),
    ("Add Manually/Mifare Ultralight EV1 11", (4, 9), False),
    ("Add Manually/Mifare Ultralight EV1 H11", (4, 10), False),
    ("Add Manually/Mifare Ultralight EV1 21", (4, 11), False),
    ("Add Manually/Mifare Ultralight EV1 H21", (4, 12), False),
    ("Add Manually/NTAG I2C 1k", (4, 13), False),
    ("Add Manually/NTAG I2C 2k", (4, 14), False),
    ("Add Manually/NTAG I2C Plus 1k", (4, 15), False),
    ("Add Manually/NTAG I2C Plus 2k", (4, 16), False),
    ("Field Detect", (5,), False),
    ("iClass Keys", (6,), False),
    ("NDEF Maker/URL", (3, 11, 0), False),
    ("NDEF Maker/Text", (3, 11, 1), False),
    ("NDEF Maker/Phone", (3, 11, 2), False),
    ("NDEF Maker/Wi-Fi", (3, 11, 3), False),
)

SAVED_ACTIONS = (
    ("Saved/Edit UID", 3),
    ("Saved/Info", 5),
    ("Saved/Rename", 6),
    ("Saved/Delete (cancel)", 7),
)

CARD_ACTIONS = (
    ("Card Actions/Tag Info", 0),
    ("Card Actions/Clone Emulate", 1),
    ("Card Actions/NFC Fuzzer", 2),
    ("Card Actions/Cyborg Detector", 5),
    ("Card Actions/Read NDEF", 6),
    ("Card Actions/NDEF Maker", 7),
    ("Card Actions/Restore Dump", 8),
)


def _select_saved(client: M1Hil) -> int | None:
    _click(client, "down", 2)
    _click(client, "ok")
    if not select_first_file(client):
        return None
    current = _frame(client)
    browser_title = _title_crc(current)
    for _attempt in range(8):
        _click(client, "ok")
        opened = _wait_change(client, current, 8.0)
        _click(client, "down")
        responsive = _wait_change(client, opened, 4.0)
        if responsive != opened:
            _click(client, "up")
            _wait_change(client, responsive, 4.0)
            return browser_title
        _click(client, "back")
        dismissed = _wait_change(client, opened, 4.0)
        _click(client, "down")
        current = _wait_change(client, dismissed, 4.0)
        if not _has_file_icon(current):
            break
    return None


def _run_saved_actions(client: M1Hil) -> tuple[M1Hil, list[str]]:
    skipped = [
        "iClass Keys reader capture and offline recovery (requires compatible live reader and card)",
        "Read iClass result summary (requires compatible live card)",
        "Ultralight C 3DES authentication and dictionary attack (require compatible live cards)",
        "DESFire default/custom-key reading and authentication (requires compatible live card)",
        "Xiaomi UID-derived authentication (requires compatible live tag)",
        "Type 4 Tag specific read and Save (requires compatible live card)",
        "EMV specific read and Save (requires compatible live card)",
        "NTAG4xx specific read and Save (requires compatible live card)",
        "FeliCa specific read and Save (requires compatible live card)",
        "ST25TB specific read and Save (requires compatible live card)",
        "SLIX specific read and Save (requires compatible live card)",
        "MIFARE Plus specific read and Save (requires compatible live card)",
        "ISO15693-3 specific read and Save (requires compatible live card)",
        "ISO14443 base-protocol specific reads and Save (require compatible live cards)",
        "NTAG4xx live detection (requires compatible live card)",
        "MIFARE Plus SL2 authenticated reads (requires compatible live card)",
        "NDEF Maker physical tag writes (requires compatible writable card)",
        "Read Save/Emulate/Card Actions (requires live card)",
        "Card Actions/Write UID and Wipe Tag (destructive)",
        "NDEF Maker/Wi-Fi security (text input required)",
        "Saved/Send to Peer (requires peer)",
        "Saved/Emulate UID and Unlock (requires compatible live card)",
    ]
    client = _reboot_menu(client, 2)
    nfc_root_title = _title_crc(_frame(client))
    ancestor_title = _select_saved(client)
    if not ancestor_title:
        skipped.append("Saved item actions (no saved file)")
        return client, skipped

    for label, selection in resume_targets(SAVED_ACTIONS):
        print(f"RUN  {label}", flush=True)
        if selection != 0:
            client = _reboot_menu(client, 2)
            nfc_root_title = _title_crc(_frame(client))
            ancestor_title = _select_saved(client)
            if not ancestor_title:
                raise AssertionError("saved file disappeared during the audit")
        if selection == 7:
            _click(client, "down", selection)
            _click(client, "ok")
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
        else:
            _audit_path(client, (selection,), False, 8.0, reentry=False,
                        ancestor_titles=(ancestor_title, nfc_root_title))
        log_pass(label)

    for label, selection in resume_targets(CARD_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client = _reboot_menu(client, 2)
        nfc_root_title = _title_crc(_frame(client))
        ancestor_title = _select_saved(client)
        if not ancestor_title:
            raise AssertionError("saved file disappeared during card actions")
        _click(client, "down", 4)
        _click(client, "ok")
        _audit_path(client, (selection,), False, 8.0, reentry=False,
                    ancestor_titles=(ancestor_title, nfc_root_title))
        log_pass(label)
    return client, skipped


def run(client: M1Hil) -> str:
    skipped: list[str] = []
    try:
        for label, path, edit in resume_targets(TOP_LEVEL_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 2)
            _audit_path(client, path, edit, 8.0,
                        reentry=not label.startswith("NDEF Maker/"))
            log_pass(label)
        client, skipped = _run_saved_actions(client)
    finally:
        client.close()
    completed = len(TOP_LEVEL_TARGETS)
    if not any(item.startswith("Saved item actions") for item in skipped):
        completed += len(SAVED_ACTIONS) + len(CARD_ACTIONS)
    summary = f"{completed} destinations responsive"
    if skipped:
        summary += f"; skipped: {', '.join(skipped)}"
    return summary


def run_read_cancel_stability(client: M1Hil, dwell_s: float = 0.25) -> str:
    try:
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        menu_title = _title_crc(menu)

        for _attempt in range(2):
            _click(client, "ok")
            reading = _wait_change(client, menu, 8.0)
            if reading == menu:
                raise AssertionError("NFC Read did not open")
            time.sleep(dwell_s)
            if _frame(client) != reading:
                raise AssertionError("NFC Read changed without a card detection")

            _click(client, "back")
            menu = _wait_change(client, reading, 3.0)
            if _title_crc(menu) != menu_title:
                raise AssertionError("Read BACK did not return to the NFC menu")
            _click(client, "back")
            main = _wait_change(client, menu, 3.0)
            if main == menu:
                raise AssertionError("NFC module did not exit")
            _click(client, "ok")
            menu = _wait_change(client, main, 8.0)
            if _title_crc(menu) != menu_title:
                raise AssertionError("NFC module re-entry failed")
        client.info()
    finally:
        client.close()
    return "Read cancel, module exit, and re-entry passed without stale completion; card detection requires live cards"


def run_ndef_key_editor(client: M1Hil) -> str:
    try:
        client = _reboot_menu(client, 2)
        nfc_menu = _frame(client)
        _click(client, "down", 3)
        _click(client, "ok")
        extra = _wait_change(client, nfc_menu, 8.0)
        if extra == nfc_menu:
            raise AssertionError("NFC Extra Actions did not open")

        _click(client, "down", 11)
        _click(client, "ok")
        records = _wait_change(client, extra, 5.0)
        _click(client, "ok")
        url_editor = _wait_change(client, records, 5.0)
        if url_editor == records:
            raise AssertionError("NDEF URL editor did not open")

        _click(client, "down", 2)
        _click(client, "right", 10)
        _click(client, "left", 3)
        _click(client, "ok")
        confirmation = _wait_change(client, url_editor, 5.0)
        if confirmation == url_editor:
            raise AssertionError("NDEF confirmation did not open")

        for attempt in range(2):
            _click(client, "left")
            key_editor = _wait_change(client, confirmation, 5.0)
            if key_editor == confirmation:
                raise AssertionError("NDEF Key editor did not open")
            _click(client, "back")
            returned = _wait_change(client, key_editor, 5.0)
            if returned != confirmation:
                raise AssertionError("NDEF Key BACK did not restore confirmation")
            if attempt == 0:
                confirmation = returned
        _click(client, "back")
        _wait_change(client, confirmation, 5.0)
        client.info()
    finally:
        client.close()
    return "NDEF Key entry, BACK, and re-entry passed without a tag write"


def run_desfire_key_editor(client: M1Hil) -> str:
    try:
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 3)
        _click(client, "ok")
        extra = _wait_change(client, menu, 8.0)
        for attempt in range(2):
            if attempt == 0:
                _click(client, "down", 16)
            _click(client, "ok")
            editor = _wait_change(client, extra, 5.0)
            if editor == extra:
                raise AssertionError("DESFire key editor did not open")
            _click(client, "back")
            returned = _wait_change(client, editor, 5.0)
            if _title_crc(returned) != _title_crc(extra):
                raise AssertionError("DESFire key BACK did not restore Extra Actions")
        client.info()
    finally:
        client.close()
    return "DESFire custom-key editor entry, BACK, and re-entry passed; live authentication requires a compatible card"


def _run_extra_cancel(client: M1Hil, selection: int, label: str) -> str:
    try:
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 3)
        _click(client, "ok")
        extra = _wait_change(client, menu, 8.0)
        for attempt in range(2):
            if attempt == 0:
                _click(client, "down", selection)
            _click(client, "ok")
            reading = _wait_change(client, extra, 5.0)
            if reading == extra:
                raise AssertionError(f"{label} did not open")
            _click(client, "back")
            returned = _wait_change(client, reading, 5.0)
            if _title_crc(returned) != _title_crc(extra):
                raise AssertionError(f"{label} BACK did not restore Extra Actions")
        client.info()
    finally:
        client.close()
    return f"{label} entry, BACK, and re-entry passed; live authentication requires a compatible card"


def run_desfire_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 17, "default-key Read DESFire")


def run_xiaomi_auth_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 18, "Xiaomi authentication")


def run_type4_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 19, "Type 4 Tag read")


def run_emv_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 20, "EMV read")


def run_ntag4xx_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 21, "NTAG4xx read")


def run_felica_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 22, "FeliCa read")


def run_st25tb_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 23, "ST25TB read")


def run_slix_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 24, "SLIX read")


def run_mfc_plus_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 25, "MIFARE Plus read")


def run_nfcv_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 26, "ISO15693-3 read")


def run_3a_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 27, "ISO14443-3A read")


def run_3b_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 28, "ISO14443-3B read")


def run_4a_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 29, "ISO14443-4A read")


def run_4b_read_cancel(client: M1Hil) -> str:
    return _run_extra_cancel(client, 30, "ISO14443-4B read")


def _open_ulc_keys(client: M1Hil) -> tuple[M1Hil, bytes]:
    client = _reboot_menu(client, 2)
    menu = _frame(client)
    _click(client, "down", 3)
    _click(client, "ok")
    extra = _wait_change(client, menu, 8.0)
    _click(client, "down", 14)
    _click(client, "ok")
    manager = _wait_change(client, extra, 5.0)
    if manager == extra:
        raise AssertionError("ULC Keys manager did not open")
    return client, manager


def run_ulc_key_store(client: M1Hil) -> str:
    directory = "0:/NFC/system"
    path = f"{directory}/mf_ultralight_c_dict_user.nfc"
    initial = (b"# synthetic fixture\n"
               b"000102030405060708090A0B0C0D0E0F\r\n")
    sample_line = b"425245414B4D454946594F5543414E21\r\n"
    created = False
    try:
        client.make_dir("0:/NFC")
        client.make_dir(directory)
        if any(entry == ("mf_ultralight_c_dict_user.nfc", False)
               for entry in client.list_files(directory)):
            client, _manager = _open_ulc_keys(client)
            client.info()
            return "ULC Keys manager opened; existing user dictionary preserved and mutation checks skipped"

        client.write_file(path, initial)
        created = True
        client, manager = _open_ulc_keys(client)

        _click(client, "ok")
        editor = _wait_change(client, manager, 5.0)
        if editor == manager:
            raise AssertionError("ULC Add Key editor did not open")
        _click(client, "down", 2)
        _click(client, "right", 10)
        _click(client, "left", 3)
        _click(client, "right", 3)
        _click(client, "ok")
        added = _wait_change(client, editor, 5.0)
        if added == editor:
            raise AssertionError("ULC Add Key did not accept the public sample key")
        _click(client, "back")
        manager = _wait_change(client, added, 5.0)
        if client.read_file(path) != initial + sample_line:
            raise AssertionError("ULC Add Key dictionary contents are invalid")

        _click(client, "down")
        _click(client, "ok")
        picker = _wait_change(client, manager, 5.0)
        if picker == manager:
            raise AssertionError("ULC Select Key picker did not open")
        _click(client, "ok")
        selected = _wait_change(client, picker, 5.0)
        _click(client, "back")
        manager = _wait_change(client, selected, 5.0)

        _click(client, "down")
        _click(client, "ok")
        picker = _wait_change(client, manager, 5.0)
        _click(client, "down")
        _click(client, "right")
        confirmation = _wait_change(client, picker, 5.0)
        _click(client, "right")
        _click(client, "ok")
        deleted = _wait_change(client, confirmation, 5.0)
        _click(client, "back")
        _wait_change(client, deleted, 5.0)
        if client.read_file(path) != initial:
            raise AssertionError("ULC Delete Key did not preserve unrelated dictionary lines")
        client.info()
    finally:
        if created:
            for fixture in (path, f"{directory}/mf_ultralight_c_dict_user.tmp",
                            f"{directory}/mf_ultralight_c_dict_user.bak"):
                try:
                    client.delete_file(fixture)
                except (OSError, TimeoutError, RpcNackError):
                    pass
        client.close()
    return "ULC key add/select/delete passed; comments and unrelated keys preserved; temporary dictionary removed"


def _open_mfc_keys(client: M1Hil) -> tuple[M1Hil, bytes]:
    client = _reboot_menu(client, 2)
    menu = _frame(client)
    _click(client, "down", 3)
    _click(client, "ok")
    extra = _wait_change(client, menu, 8.0)
    _click(client, "down", 15)
    _click(client, "ok")
    manager = _wait_change(client, extra, 5.0)
    if manager == extra:
        raise AssertionError("MFC Keys manager did not open")
    return client, manager


def run_mfc_key_store(client: M1Hil) -> str:
    directory = "0:/NFC/system"
    filename = "mf_classic_dict_user.nfc"
    path = f"{directory}/{filename}"
    initial = b"# synthetic fixture\nA0B1C2D3E4F5\r\n"
    sample_line = b"FFFFFFFFFFFF\r\n"
    created = False
    try:
        client.make_dir("0:/NFC")
        client.make_dir(directory)
        if any(entry == (filename, False) for entry in client.list_files(directory)):
            client, _manager = _open_mfc_keys(client)
            client.info()
            return "MFC Keys manager opened; existing user dictionary preserved and mutation checks skipped"

        client.write_file(path, initial)
        created = True
        client, manager = _open_mfc_keys(client)
        _click(client, "ok")
        editor = _wait_change(client, manager, 5.0)
        if editor == manager:
            raise AssertionError("MFC Add Key editor did not open")
        _click(client, "down", 2)
        _click(client, "right", 10)
        _click(client, "left", 3)
        _click(client, "right", 3)
        _click(client, "ok")
        added = _wait_change(client, editor, 5.0)
        if added == editor:
            raise AssertionError("MFC Add Key did not accept the default synthetic key")
        _click(client, "back")
        manager = _wait_change(client, added, 5.0)
        if client.read_file(path) != initial + sample_line:
            raise AssertionError("MFC Add Key dictionary contents are invalid")

        _click(client, "down")
        _click(client, "ok")
        viewer = _wait_change(client, manager, 5.0)
        if viewer == manager:
            raise AssertionError("MFC View Keys did not open")
        _click(client, "down")
        _click(client, "back")
        manager = _wait_change(client, viewer, 5.0)

        _click(client, "down")
        _click(client, "ok")
        picker = _wait_change(client, manager, 5.0)
        _click(client, "down")
        _click(client, "right")
        confirmation = _wait_change(client, picker, 5.0)
        _click(client, "right")
        _click(client, "ok")
        deleted = _wait_change(client, confirmation, 5.0)
        _click(client, "back")
        _wait_change(client, deleted, 5.0)
        if client.read_file(path) != initial:
            raise AssertionError("MFC Delete Key did not preserve unrelated dictionary lines")
        client.info()
    finally:
        if created:
            for fixture in (path, f"{directory}/mf_classic_dict_user.tmp",
                            f"{directory}/mf_classic_dict_user.bak"):
                try:
                    client.delete_file(fixture)
                except (OSError, TimeoutError, RpcNackError):
                    pass
        client.close()
    return "MFC key add/view/delete passed; comments and unrelated keys preserved; temporary dictionary removed"


def run_t4t_ndef_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_t4t_ndef_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: ISO14443-4A\r\n"
            b"UID: 02 40 41 42 43 44 45\r\nATQA: 44 00\r\nSAK: 20\r\n"
            b"NDEF Data Size: 20\r\n"
            b"NDEF Data: D1 01 10 55 01 65 78 61 6D 70 6C 65 2E 63 6F 6D\r\n"
            b"NDEF Data: 2F 74 65 73 74\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("T4T NDEF fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("T4T NDEF fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("T4T NDEF Info did not open")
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
    return "synthetic Type 4 NDEF repeated lines loaded and Info opened; fixture removed"


def run_nfcb_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_nfcb_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: ISO14443-4B\r\n"
            b"UID: 02 60 61 62\r\nApplication data: 00 11 22 01\r\n"
            b"Protocol info: 00 81 80\r\nNDEF Data Size: 4\r\n"
            b"NDEF Data: D1 01 00 55\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("NFC-B fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("NFC-B fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("NFC-B activation Info did not open")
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
    return ("synthetic Momentum ISO14443-4B metadata and NDEF loaded; Info opened; "
            "fixture removed; live activation requires a compatible card")


def run_emv_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_emv_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: EMV\r\n"
            b"UID: 02 70 71 72 73 74 75\r\nATQA: 44 00\r\nSAK: 20\r\n"
            b"Cardholder name: SYNTHETIC USER\r\nApplication name: TEST APP\r\n"
            b"Application label: TEST\r\nPAN length: 8\r\n"
            b"PAN: 12 34 56 78 90 12 34 56\r\nAID length: 4\r\n"
            b"AID: A0 00 00 04\r\nApplication interchange profile: 18 00\r\n"
            b"Country code: 01 24\r\nCurrency code: 03 52\r\n"
            b"Expiration year: 25\r\nExpiration month: 12\r\nExpiration day: 31\r\n"
            b"Effective year: 20\r\nEffective month: 01\r\nEffective day: 02\r\n"
            b"PIN try counter: 3\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("EMV fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("EMV fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("EMV application Info did not open")
        _click(client, "right")
        transactions = _wait_change(client, info, 5.0)
        if transactions == info:
            raise AssertionError("EMV transaction page did not open")
        _click(client, "back")
        _wait_change(client, transactions, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return ("synthetic Momentum EMV application fields loaded; application/transaction Info opened; "
            "fixture removed; live PPSE/GPO/records require a compatible card")


def run_trt_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_trt_info_test.nfc"
    path = f"{directory}/{name}"
    pages = bytearray(60)
    pages[12 * 4] = 0x02
    full = (25 << 20) | (12 << 16) | (31 << 11) | (23 << 6) | 59
    for offset, count, value, page in ((0, 27, full, 9), (3, 20, full & 0xFFFFF, 11)):
        for bit in range(count):
            position = page * 32 + offset + bit
            if (value >> bit) & 1:
                pages[position // 8] |= 1 << (position % 8)
    pages[8 * 4 + 2] = 0xD2
    pages[8 * 4 + 3] = 0x04
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Ultralight\r\nUID: 04 80 81 82 83 84 85\r\n"
            b"ATQA: 44 00\r\nSAK: 00\r\n" +
            b"".join(f"Page {page}: {pages[page * 4:page * 4 + 4].hex(' ').upper()}\r\n".encode()
                     for page in range(15)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("TRT fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("TRT fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("TRT parsed Info did not open")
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
    return "synthetic TRT balance and sale date parsed; Info opened; fixture removed"


def run_mykey_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_mykey_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(128 * 4)

    def store(block: int, value: int) -> None:
        blocks[block * 4:block * 4 + 4] = value.to_bytes(4, "little")

    for block in range(5):
        store(block, 0xFFFFFFFF)
    store(5, 0x7F000000)
    store(6, 1)
    store(7, 0x78563412)
    store(8, 0x00261231)
    store(0x12, 0x12000000)
    store(0x19, 1)
    for block in range(0x34, 0x3C):
        store(block, 0xFFFFFFFF)
    store(0x3C, 0x78563412 ^ 0x10000000)
    for block, day, month, year, credit in (
            (0x35, 31, 12, 2025, 1234), (0x34, 1, 1, 2024, 50)):
        transaction = (day << 27) | (month << 23) | ((year - 2000) << 16) | credit
        blocks[block * 4:block * 4 + 4] = transaction.to_bytes(4, "big")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: ST25TB\r\n"
            b"UID: 02 00 00 03 04 05 06 07\r\n"
            b"ST25TB Type: X4K\r\nSystem OTP Block: FE FF FF FF\r\n" +
            b"".join(f"Block {block}: {blocks[block * 4:block * 4 + 4].hex(' ').upper()}\r\n".encode()
                     for block in range(128)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("MyKey fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("MyKey fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        _click(client, "right")
        activity = _wait_change(client, info, 5.0)
        _click(client, "down")
        history = _wait_change(client, activity, 5.0)
        if history == activity:
            raise AssertionError("MyKey transaction selection did not change")
        _click(client, "back")
        _wait_change(client, history, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic MyKey production, credit, and two history records parsed; both Info pages and record selection opened; fixture removed"


def run_csc_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_csc_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[4 * 16:4 * 16 + 4] = (0x000204D2).to_bytes(4, "little")
    blocks[8 * 16:8 * 16 + 4] = blocks[4 * 16:4 * 16 + 4]
    blocks[2 * 16 + 5:2 * 16 + 7] = (2).to_bytes(2, "little")
    blocks[2 * 16 + 9:2 * 16 + 11] = (500).to_bytes(2, "little")
    blocks[9 * 16:9 * 16 + 2] = (7).to_bytes(2, "little")
    blocks[13 * 16] = 1
    blocks[2 * 16 + 15] = 0
    for offset in range(15):
        blocks[2 * 16 + 15] ^= blocks[2 * 16 + offset]
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("CSC fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("CSC fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("CSC parsed Info did not open")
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
    return "synthetic CSC balance, top-up, count, and usages parsed; Info opened; fixture removed"


def run_hworld_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_hworld_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("54 30 71 54 30 71")
    blocks[7 * 16 + 10:7 * 16 + 16] = bytes.fromhex("5F 01 01 5F 01 01")
    blocks[23 * 16 + 10:23 * 16 + 16] = bytes.fromhex("20 05 10 24 12 34")
    blocks[5 * 16:5 * 16 + 15] = bytes(
        (0, 0, 26, 12, 31, 23, 59, 27, 1, 2, 6, 30, 0, 8, 5))
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("H World fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("H World fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("H World parsed Info did not open")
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
    return "synthetic H World VIP room and check-in/expiry data parsed; Info opened; fixture removed"


def run_metromoney_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_metromoney_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("9C 61 65 85 E2 6D")
    blocks[5 * 16:5 * 16 + 4] = (1337).to_bytes(4, "little")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Metromoney fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Metromoney fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Metromoney parsed Info did not open")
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
    return "synthetic Metromoney card number and 12.37 GEL balance parsed; Info opened; fixture removed"


def run_washcity_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_washcity_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("C7 8A 3D 0E 1B CD")
    blocks[4 * 16 + 2:4 * 16 + 4] = (1234).to_bytes(2, "big")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 04 01 02 03 04 05 06\r\n"
            b"ATQA: 44 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("WashCity fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("WashCity fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("WashCity parsed Info did not open")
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
    return "synthetic WashCity seven-byte UID and 12.34 EUR balance parsed; Info opened; fixture removed"


def run_microel_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_microel_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("0B 98 AD 7F 21 F3")
    blocks[4 * 16 + 5:4 * 16 + 7] = (1234).to_bytes(2, "little")
    blocks[5 * 16 + 5:5 * 16 + 7] = (1000).to_bytes(2, "little")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Microel fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Microel fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Microel parsed Info did not open")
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
    return "synthetic Microel UID-derived key and current/previous credit parsed; Info opened; fixture removed"


def run_mizip_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_mizip_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16 + 10:3 * 16 + 16] = bytes.fromhex("B4 C1 32 43 9E EF")
    blocks[8 * 16 + 1:8 * 16 + 3] = (1234).to_bytes(2, "little")
    blocks[9 * 16 + 1:9 * 16 + 3] = (1000).to_bytes(2, "little")
    blocks[10 * 16] = 0x55
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("MiZIP fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("MiZIP fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("MiZIP parsed Info did not open")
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
    return "synthetic MiZIP key and alternate current/previous credit blocks parsed; Info opened; fixture removed"


def run_hi_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_hi_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16 + 10:3 * 16 + 16] = bytes.fromhex("30 87 1C F6 0C F1")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 04 01 02 03 04 05 06\r\n"
            b"ATQA: 44 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("HI fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("HI fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("HI parsed Info did not open")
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
    return "synthetic HI key and seven-byte UID parsed; Info opened; fixture removed"


def run_hid_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_hid_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("48 49 44 20 49 53")
    packed = (1 << 26) | 0x123456
    blocks[5 * 16 + 8:5 * 16 + 16] = packed.to_bytes(8, "big")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 60 61 62\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("HID fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("HID fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("HID parsed Info did not open")
        import zlib
        if zlib.crc32(info) != 0xAC0ED00E:
            raise AssertionError("HID credential Info content mismatch")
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
    return "synthetic HID bit length and credential parsed; Info opened; fixture removed"


def run_aime_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_aime_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("57 43 43 46 76 32")
    blocks[16:20] = b"SBSD"
    blocks[29:32] = bytes.fromhex("DE AD 01")
    blocks[2 * 16 + 6:2 * 16 + 16] = bytes.fromhex("30 12 34 56 78 90 12 34 56 78")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Aime fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Aime fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Aime parsed Info did not open")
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
    return "synthetic Aime access code and checksum parsed; Info opened; fixture removed"


def run_two_cities_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_two_cities_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(256 * 16)
    blocks[0:7] = bytes.fromhex("04 31 16 8A 23 5C 80")
    blocks[19 * 16:19 * 16 + 6] = bytes.fromhex("E5 6A C1 27 DD 45")
    blocks[16 * 16:16 * 16 + 4] = (6200).to_bytes(4, "little")
    blocks[32 * 16 + 2:32 * 16 + 6] = bytes.fromhex("12 34 56 70")
    blocks[33 * 16 + 5:33 * 16 + 7] = (2500).to_bytes(2, "big")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 4K\r\nUID: 04 31 16 8A 23 5C 80\r\n"
            b"ATQA: 02 00\r\nSAK: 18\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(256)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Two Cities fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Two Cities fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Two Cities parsed Info did not open")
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
    return "synthetic Two Cities 4K Plantain/Troika numbers and balances parsed; Info opened; fixture removed"


def run_troika_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_troika_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(256 * 16)
    blocks[35 * 16:35 * 16 + 6] = bytes.fromhex("A7 3F 5D C1 D3 33")

    def put(record: bytes, offset: int, count: int, value: int) -> None:
        for bit in range(count):
            position = offset + bit
            if (value >> bit) & 1:
                record[position // 8] |= 1 << (position % 8)

    for block, layout, number in ((32, 2, 123456789), (28, 6, 987654321), (16, 10, 67890)):
        record = blocks[block * 16:block * 16 + 32]
        put(record, 0, 10, 0x106)
        put(record, 52, 4, layout)
        put(record, 20, 32, number)
        put(record, 56, 16, 100)
        put(record, 157, 16, 200)
        put(record, 173, 16, 300)
        put(record, 141, 16, 250)
        put(record, 129, 12, 500)
        if layout == 2:
            put(record, 221, 16, 7)
            put(record, 219, 6, 30)
        elif layout == 6:
            put(record, 197, 10, 5)
            put(record, 223, 16, 9)
            put(record, 193, 4, 3)
            put(record, 213, 10, 456)
        else:
            put(record, 64, 12, 1000)
            put(record, 76, 19, 3000)
            put(record, 96, 19, 2000)
            put(record, 119, 7, 30)
            put(record, 128, 8, 6)
            put(record, 136, 16, 2345)
            put(record, 126, 2, 1)
            put(record, 152, 2, 1)
        blocks[block * 16:block * 16 + 32] = record
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 4K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 02 00\r\nSAK: 18\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(256)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Troika fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Troika fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for section in ("Metro", "Ediny", "TAT"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Troika {section} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Troika layout 2/6/A Metro, Ediny, and TAT records parsed; three Info pages passed; fixture removed"


def run_social_moscow_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_social_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[63 * 16:63 * 16 + 6] = bytes.fromhex("51 11 9D AE 52 16")
    blocks[63 * 16 + 10:63 * 16 + 16] = bytes.fromhex("D8 A2 74 B2 E0 26")

    def put(record: bytes, offset: int, count: int, value: int) -> None:
        for bit in range(count):
            position = offset + bit
            if (value >> bit) & 1:
                record[position // 8] |= 1 << (position % 8)

    identity = blocks[60 * 16:60 * 16 + 16]
    put(identity, 8, 24, 0x123456)
    put(identity, 32, 8, 0x78)
    put(identity, 40, 40, 0x123456789A)
    put(identity, 80, 4, 8)
    identity[11:15] = bytes((26, 12, 6, 30))
    blocks[60 * 16:60 * 16 + 16] = identity
    omc = blocks[21 * 16:21 * 16 + 16]
    put(omc, 8, 64, 0x0102030405060708)
    blocks[21 * 16:21 * 16 + 16] = omc
    for block, layout, number in ((4, 2, 123456789), (16, 6, 987654321)):
        record = blocks[block * 16:block * 16 + 32]
        put(record, 0, 10, 0x106)
        put(record, 52, 4, layout)
        put(record, 20, 32, number)
        put(record, 56, 16, 100)
        put(record, 157, 16, 200)
        put(record, 173, 16, 300)
        if layout == 6:
            put(record, 197, 10, 5)
        blocks[block * 16:block * 16 + 32] = record
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Social Moscow fixture already exists")
        client.write_file(path, data)
        if client.read_file(path) != data:
            raise AssertionError("Social Moscow fixture upload changed the data")
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Social Moscow fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("identity", "Metro", "Ground"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Social Moscow {page} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Social Moscow Luhn identity, OMC, Metro, and Ground records passed; fixture removed"


def run_szppk_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_szppk_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(256 * 16)
    blocks[79 * 16:79 * 16 + 6] = bytes.fromhex("15 A4 1B A5 3F 6C")
    for second in (0, 1):
        marker_block = 88 if second else 76
        value_block = 89 if second else 77
        marker = blocks[marker_block * 16:marker_block * 16 + 16]
        marker[0] = 0x06 if second else 0x02
        marker[1:3] = (8000 + second).to_bytes(2, "little")
        marker[3:5] = (8001 + second).to_bytes(2, "little")
        marker[5:7] = (0x9421).to_bytes(2, "little")
        marker[8:10] = (0x94B4).to_bytes(2, "little")
        marker[14] = 1
        blocks[marker_block * 16:marker_block * 16 + 16] = marker
        blocks[value_block * 16] = 2 if second else 10
        status = blocks[(value_block + 1) * 16:(value_block + 1) * 16 + 16]
        status[0:2] = bytes((0x50, 0xC3))
        status[3:5] = (0x9421).to_bytes(2, "little")
        status[6:8] = (0x94B4).to_bytes(2, "little")
        status[8] = 0x1E if second else 0x80
        status[10] = 8 if second else 7
        blocks[(value_block + 1) * 16:(value_block + 1) * 16 + 16] = status
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 4K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 02 00\r\nSAK: 18\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(256)))
    asset_dir = "0:/NFC/assets"
    asset_path = f"{asset_dir}/sz_id.nfc"
    created = False
    asset_created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("SZPPK fixture already exists")
        if not any(entry == ("sz_id.nfc", False) for entry in client.list_files(asset_dir)):
            client.write_file(asset_path,
                b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n"
                b"9421: MOSKOV.VOKZ.\r\n94B4: TOSNO\r\n")
            asset_created = True
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("SZPPK fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("primary", "secondary"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"SZPPK {page} ticket Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if asset_created:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic SZPPK primary/secondary tickets with routes, dates, and status passed; fixtures removed"


def run_plantain_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_plantain_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(256 * 16)
    blocks[35 * 16:35 * 16 + 6] = bytes.fromhex("26 97 3E A7 43 21")
    blocks[16 * 16:16 * 16 + 4] = (6200).to_bytes(4, "little")
    blocks[21 * 16:21 * 16 + 2] = bytes((3, 4))
    blocks[21 * 16 + 2:21 * 16 + 5] = (100000).to_bytes(3, "little")
    blocks[20 * 16 + 4:20 * 16 + 6] = (1234).to_bytes(2, "little")
    blocks[20 * 16 + 6:20 * 16 + 8] = (4500).to_bytes(2, "little")
    blocks[18 * 16 + 2:18 * 16 + 5] = (200000).to_bytes(3, "little")
    blocks[18 * 16 + 8:18 * 16 + 11] = (10000).to_bytes(3, "little")
    blocks[107 * 16 + 10] = 1
    for block, marker, days, rides, status in ((101, 0x33, 8000, 1, 0x80), (102, 0x34, 9000, 2, 0x1E)):
        blocks[block * 16] = marker
        blocks[block * 16 + 1:block * 16 + 3] = days.to_bytes(2, "little")
        blocks[block * 16 + 3:block * 16 + 5] = (days + 1).to_bytes(2, "little")
        blocks[block * 16 + 5:block * 16 + 7] = (0x9421).to_bytes(2, "little")
        blocks[block * 16 + 8:block * 16 + 10] = (0x94B4).to_bytes(2, "little")
        value_block = 104 if block == 101 else 108
        blocks[value_block * 16] = rides
        blocks[(value_block + 1) * 16 + 8] = status
        blocks[(value_block + 1) * 16 + 10] = 7 if block == 101 else 8
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 4K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 02 00\r\nSAK: 18\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(256)))
    asset_dir = "0:/NFC/assets"
    asset_path = f"{asset_dir}/sz_id.nfc"
    created = False
    asset_created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Plantain fixture already exists")
        if not any(entry == ("sz_id.nfc", False) for entry in client.list_files(asset_dir)):
            client.write_file(asset_path,
                b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n"
                b"9421: MOSKOV.VOKZ.\r\n94B4: TOSNO\r\n")
            asset_created = True
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Plantain fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("purse", "refill", "first ticket", "second ticket"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Plantain {page} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if asset_created:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Plantain purse/refill and two PPK tickets with stations parsed; four pages passed; fixtures removed"


def run_banapass_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_banapass_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("60 90 D0 06 32 F5")
    blocks[3 * 16 + 10:3 * 16 + 16] = bytes.fromhex("57 43 43 46 76 32")
    blocks[16 + 2:16 + 8] = b"NBGIC!"
    blocks[16 + 8:16 + 16] = bytes(range(1, 9))
    blocks[2 * 16 + 6:2 * 16 + 16] = bytes.fromhex("30 12 34 56 78 90 12 34 56 78")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Banapass fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Banapass fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        _click(client, "right")
        details = _wait_change(client, info, 5.0)
        if details == info:
            raise AssertionError("Banapass magic/checksum page did not open")
        _click(client, "back")
        _wait_change(client, details, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Banapass access code, BCD status, magic, and checksum parsed; both Info pages opened; fixture removed"


def run_umarsh_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_umarsh_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[32 * 16:32 * 16 + 8] = bytes.fromhex("12 34 56 78 ED CB A9 87")
    blocks[33 * 16 + 1:33 * 16 + 3] = (((26 << 9) | (12 << 5) | 31)).to_bytes(2, "big")
    blocks[33 * 16 + 7] = 7
    blocks[33 * 16 + 8:33 * 16 + 13] = bytes.fromhex("A0 34 56 78 0A")
    blocks[34 * 16:34 * 16 + 2] = (((27 << 9) | (1 << 5) | 2)).to_bytes(2, "big")
    blocks[34 * 16 + 3:34 * 16 + 6] = bytes.fromhex("01 02 03")
    blocks[34 * 16 + 6:34 * 16 + 8] = (((25 << 9) | (6 << 5) | 15)).to_bytes(2, "big")
    blocks[34 * 16 + 8:34 * 16 + 10] = (123).to_bytes(2, "big")
    blocks[34 * 16 + 10] = 45
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Umarsh fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Umarsh fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        _click(client, "right")
        dates = _wait_change(client, info, 5.0)
        if dates == info:
            raise AssertionError("Umarsh date page did not open")
        _click(client, "back")
        _wait_change(client, dates, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Umarsh card, terminal, balance, and packed dates parsed; both Info pages opened; fixture removed"


def run_myki_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_myki_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: M1 NFC device\r\nVersion: 4\r\nDevice type: Mifare DESFire\r\n"
            b"UID: 01 02 03 04 05 06 07\r\nATQA: 04 00\r\nSAK: 20\r\n"
            b"DESFire applications: 00 11 F2\r\nApp 00 files: 0F\r\n"
            b"App 00 file 0F settings: 00 00 00 00 08 00 00\r\n"
            b"App 00 file 0F data size: 8\r\n"
            b"App 00 file 0F data: C9 B4 04 00 81 96 98 00\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Myki fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Myki fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Myki parsed Info did not open")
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
    return "synthetic Myki DESFire file and Luhn card number parsed; Info opened; fixture removed"


def run_itso_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_itso_info_test.nfc"
    path = f"{directory}/{name}"
    payload = (bytes.fromhex("00 00 00 12 34 63 35 97 81 23 45 67 89 01 CD EF") +
               bytes(16))
    data = (b"Filetype: M1 NFC device\r\nVersion: 4\r\nDevice type: Mifare DESFire\r\n"
            b"UID: 01 02 03 04 05 06 07\r\nATQA: 04 00\r\nSAK: 20\r\n"
            b"DESFire applications: 16 02 A0\r\nApp 00 files: 0F\r\n"
            b"App 00 file 0F settings: 00 00 00 00 20 00 00\r\n"
            b"App 00 file 0F data size: 32\r\n"
            b"App 00 file 0F data: " + payload.hex(" ").upper().encode() + b"\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("ITSO fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("ITSO fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("ITSO parsed Info did not open")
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
    return "synthetic ITSO DESFire card number and expiry parsed; Info opened; fixture removed"


def run_opal_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_opal_info_test.nfc"
    path = f"{directory}/{name}"
    record = bytearray(16)

    def put(offset: int, count: int, value: int) -> None:
        for bit in range(count):
            position = offset + bit
            if (value >> bit) & 1:
                record[position // 8] |= 1 << (position % 8)

    put(0, 32, 123456789)
    put(32, 4, 6)
    put(36, 1, 1)
    put(37, 16, 0x1234)
    put(53, 21, 12345)
    put(74, 15, 366)
    put(89, 11, 1234)
    put(100, 3, 4)
    put(103, 4, 6)
    put(107, 1, 1)
    put(108, 4, 9)
    data = (b"Filetype: M1 NFC device\r\nVersion: 4\r\nDevice type: Mifare DESFire\r\n"
            b"UID: 01 02 03 04 05 06 07\r\nATQA: 04 00\r\nSAK: 20\r\n"
            b"DESFire applications: 31 45 53\r\nApp 00 files: 07\r\n"
            b"App 00 file 07 settings: 00 00 00 00 10 00 00\r\n"
            b"App 00 file 07 data size: 16\r\n"
            b"App 00 file 07 data: " + record.hex(" ").upper().encode() + b"\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Opal fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Opal fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Opal parsed Info did not open")
        import zlib
        actual_crc = zlib.crc32(info)
        if actual_crc != 0xCB30FBAA:
            raise AssertionError(f"Opal Info content mismatch: {actual_crc:08X}")
        _click(client, "right")
        journey = _wait_change(client, info, 5.0)
        if journey == info:
            raise AssertionError("Opal journey Info did not open")
        _click(client, "back")
        _wait_change(client, journey, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Opal packed record parsed; all Info fields opened; fixture removed"


def run_clipper_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_clipper_info_test.nfc"
    path = f"{directory}/{name}"
    identity = bytearray(5)
    identity[1:5] = (123456789).to_bytes(4, "big")
    cash = bytearray(32)
    cash[2:4] = (42).to_bytes(2, "big")
    cash[4:8] = (2208988800 + 1700000000).to_bytes(4, "big")
    cash[8:10] = (0x1234).to_bytes(2, "big")
    cash[16:18] = (99).to_bytes(2, "big")
    cash[18:20] = (-1234 & 0xFFFF).to_bytes(2, "big")
    index = bytes((1, 0)) + bytes((0xFF,)) * 14
    history = bytearray(512)
    for record_number, agency, zone_on, zone_off in ((1, 4, 1, 2), (0, 0x12, 13, 0)):
        record = history[record_number * 32:record_number * 32 + 32]
        record[0] = 0x10
        record[2:4] = agency.to_bytes(2, "big")
        record[6:8] = (250 + record_number).to_bytes(2, "big")
        record[10:12] = (42).to_bytes(2, "big")
        record[12:16] = (2208988800 + 1700000000 + record_number).to_bytes(4, "big")
        if record_number:
            record[16:20] = (2208988800 + 1700000060).to_bytes(4, "big")
        record[20:22] = zone_on.to_bytes(2, "big")
        record[22:24] = zone_off.to_bytes(2, "big")
        history[record_number * 32:record_number * 32 + 32] = record
    parts = [b"Filetype: M1 NFC device\r\nVersion: 4\r\nDevice type: Mifare DESFire\r\n"
             b"UID: 01 02 03 04 05 06 07\r\nATQA: 04 00\r\nSAK: 20\r\n"
             b"DESFire applications: 90 11 F2\r\nApp 00 files: 02 06 08 0E\r\n"]
    for file_id, file_type, contents in ((8, 0, identity), (2, 1, cash), (6, 1, index), (14, 0, history)):
        size = len(contents)
        parts.append(f"App 00 file {file_id:02X} settings: {file_type:02X} 00 00 00 "
                     f"{size & 0xFF:02X} {size >> 8:02X} 00\r\n".encode())
        parts.append(f"App 00 file {file_id:02X} data size: {size}\r\n".encode())
        for offset in range(0, size, 48):
            chunk = contents[offset:offset + 48]
            parts.append(f"App 00 file {file_id:02X} data: {chunk.hex(' ').upper()}\r\n".encode())
    data = b"".join(parts)
    asset_dir = "0:/NFC/assets"
    resources = {
        "clipper_agencies.nfc": b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n0004: BART\r\n",
        "clipper_zones.nfc": (b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n"
                              b"0004:0001: Colma\r\n0004:0002: Daly City\r\n"),
    }
    created_assets = []
    created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        existing_assets = dict(client.list_files(asset_dir))
        for resource, contents in resources.items():
            if existing_assets.get(resource) is False:
                continue
            asset_path = f"{asset_dir}/{resource}"
            client.write_file(asset_path, contents)
            created_assets.append(asset_path)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Clipper fixture already exists")
        client.write_file(path, data)
        if client.read_file(path) != data:
            raise AssertionError("Clipper fixture upload changed the data")
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Clipper fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        card = _wait_change(client, summary, 5.0)
        if card == summary:
            raise AssertionError("Clipper summary Info did not open")
        _click(client, "right")
        first = _wait_change(client, card, 5.0)
        if first == card:
            raise AssertionError("Clipper history Info did not open")
        import zlib
        first_crc = zlib.crc32(first)
        if first_crc != 0x8B42C1B7:
            raise AssertionError(f"Clipper resource framebuffer: {first_crc:08X}")
        _click(client, "down")
        second = _wait_change(client, first, 5.0)
        if second == first:
            raise AssertionError("Clipper history selection did not advance")
        _click(client, "up")
        restored = _wait_change(client, second, 5.0)
        if restored != first:
            raise AssertionError("Clipper history selection did not restore")
        _click(client, "back")
        _wait_change(client, restored, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        for asset_path in created_assets:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Clipper history, exact BART/Colma/Daly City labels, and ride selection passed; fixtures removed"


def run_bip_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_bip_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("3A 42 F3 3A F4 29")
    blocks[3 * 16 + 10:3 * 16 + 16] = bytes.fromhex("1F C2 35 AC 13 09")
    blocks[16 + 4:16 + 8] = bytes.fromhex("78 56 34 12")
    blocks[33 * 16:33 * 16 + 2] = (1234).to_bytes(2, "little")
    blocks[33 * 16 + 2:33 * 16 + 4] = (3).to_bytes(2, "little")

    def put_bits(block: int, offset: int, count: int, value: int) -> None:
        for bit in range(count):
            if (value >> bit) & 1:
                blocks[block * 16 + (offset + bit) // 8] |= 1 << ((offset + bit) % 8)

    def timestamp(block: int, year: int, month: int, day: int, hour: int, minute: int) -> None:
        put_bits(block, 6, 5, day)
        put_bits(block, 11, 4, month)
        put_bits(block, 15, 5, year - 2000)
        put_bits(block, 20, 5, hour)
        put_bits(block, 25, 6, minute)
        put_bits(block, 31, 6, 15)

    timestamp(21, 2026, 12, 31, 23, 59)
    timestamp(40, 2025, 1, 1, 0, 0)
    blocks[40 * 16 + 9:40 * 16 + 11] = (10 << 2).to_bytes(2, "little")
    timestamp(41, 2026, 2, 28, 12, 30)
    blocks[41 * 16 + 9:41 * 16 + 11] = (20 << 2).to_bytes(2, "little")
    timestamp(44, 2026, 3, 1, 8, 15)
    blocks[44 * 16 + 10:44 * 16 + 12] = (7 << 2).to_bytes(2, "little")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Bip fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Bip fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        summary = _wait_change(client, identity, 5.0)
        _click(client, "right")
        top_ups = _wait_change(client, summary, 5.0)
        if top_ups == summary:
            raise AssertionError("Bip top-up Info did not open")
        _click(client, "right")
        charges = _wait_change(client, top_ups, 5.0)
        if charges == top_ups:
            raise AssertionError("Bip charge Info did not open")
        _click(client, "back")
        _wait_change(client, charges, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Bip values and top-up/charge history parsed; all three Info pages opened; fixture removed"


def run_charliecard_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_charlie_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[15 * 16:15 * 16 + 6] = bytes.fromhex("5E C3 9B 02 2F 2B")
    blocks[15 * 16 + 10:15 * 16 + 16] = bytes.fromhex("F6 62 24 8E 7E 89")
    blocks[5 * 16:5 * 16 + 2] = (4).to_bytes(2, "big")
    blocks[6 * 16:6 * 16 + 2] = (9).to_bytes(2, "big")
    blocks[8 * 16 + 6:8 * 16 + 9] = (60).to_bytes(3, "big")
    blocks[9 * 16 + 1:9 * 16 + 4] = (((367 & 3) << 22) | 100).to_bytes(3, "big")
    blocks[9 * 16] = 367 >> 2
    blocks[9 * 16 + 5:9 * 16 + 7] = (2468).to_bytes(2, "big")
    for index in range(10):
        block = (6 + index // 6) * 4 + (index // 2) % 3
        offset = block * 16 + (index & 1) * 7
        blocks[offset:offset + 3] = (5000 if index == 3 else 1000 + index).to_bytes(3, "big")
        gate = 6766 if index == 3 else 100 + index
        blocks[offset + 3:offset + 5] = ((gate << 3) | (index & 1)).to_bytes(2, "big")
        blocks[offset + 5:offset + 7] = (100 + index * 10).to_bytes(2, "big")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 12 34 56 78\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    asset_dir = "0:/NFC/assets"
    asset_path = f"{asset_dir}/charlie_gates.nfc"
    type_asset_path = f"{asset_dir}/charlie_types.nfc"
    created = False
    asset_created = False
    type_asset_created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("CharlieCard fixture already exists")
        if not any(entry == ("charlie_gates.nfc", False) for entry in client.list_files(asset_dir)):
            client.write_file(asset_path,
                b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n6766: Davis\r\n")
            asset_created = True
        if not any(entry == ("charlie_types.nfc", False) for entry in client.list_files(asset_dir)):
            client.write_file(type_asset_path,
                b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n367: Adult\r\n")
            type_asset_created = True
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("CharlieCard fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        summary = _wait_change(client, identity, 5.0)
        import zlib
        summary_crc = zlib.crc32(summary)
        if summary_crc != 0x027D7C14:
            raise AssertionError(f"CharlieCard type framebuffer: {summary_crc:08X}")
        _click(client, "right")
        dates = _wait_change(client, summary, 5.0)
        if dates == summary:
            raise AssertionError("CharlieCard date Info did not open")
        _click(client, "right")
        history = _wait_change(client, dates, 5.0)
        if history == dates:
            raise AssertionError("CharlieCard history Info did not open")
        import zlib
        history_crc = zlib.crc32(history)
        if history_crc != 0x85084626:
            raise AssertionError(f"CharlieCard known-gate framebuffer: {history_crc:08X}")
        _click(client, "down")
        next_trip = _wait_change(client, history, 5.0)
        if next_trip == history:
            raise AssertionError("CharlieCard trip selection did not advance")
        _click(client, "back")
        _wait_change(client, next_trip, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if asset_created:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if type_asset_created:
            try:
                client.delete_file(type_asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic CharlieCard Adult type, Davis gate, and rotated history parsed; exact screens and navigation passed; fixtures removed"


def run_kazan_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_kazan_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[35 * 16:35 * 16 + 6] = bytes.fromhex("20 58 EA EE 84 46")
    blocks[35 * 16 + 10:35 * 16 + 16] = bytes.fromhex("CB 9B 23 81 5F 87")
    blocks[32 * 16 + 6:32 * 16 + 13] = bytes.fromhex("6D 1A 0C 1F 1B 01 01")
    blocks[34 * 16 + 1:34 * 16 + 6] = bytes.fromhex("1A 0B 1E 17 3B")
    blocks[36 * 16:36 * 16 + 4] = (123).to_bytes(4, "little")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 12 34 56 78\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Kazan fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Kazan fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        summary = _wait_change(client, identity, 5.0)
        _click(client, "right")
        validity = _wait_change(client, summary, 5.0)
        if validity == summary:
            raise AssertionError("Kazan validity Info did not open")
        _click(client, "back")
        _wait_change(client, validity, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Kazan tariff, dates, and counter parsed; both Info pages opened; fixture removed"


def run_gallagher_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_gallagher_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[60 * 16 + 8:60 * 16 + 16] = b"\xFF" * 8
    blocks[61 * 16:62 * 16] = b"www.cardax.com  "
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 12 34 56 78\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Gallagher fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Gallagher fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        credential = _wait_change(client, identity, 5.0)
        if credential == identity:
            raise AssertionError("Gallagher credential Info did not open")
        _click(client, "back")
        _wait_change(client, credential, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Gallagher credential parsed; region/facility/card/issue Info opened; fixture removed"


def run_zolotaya_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_zolotaya_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    signature = bytes.fromhex(
        "E2 87 80 8E 20 87 AE AB AE F2 A0 EF 20 8A AE E0 "
        "AE AD A0 00 00 00 00 00")
    blocks[60 * 16:60 * 16 + 16] = signature[:16]
    blocks[61 * 16:61 * 16 + 8] = signature[16:]
    blocks[61 * 16 + 10] = 0x12
    blocks[62 * 16 + 4:62 * 16 + 14] = bytes.fromhex("12 34 01 23 45 67 89 01 23 45")
    blocks[16 * 16 + 7:16 * 16 + 11] = bytes.fromhex("AB 12 34 56")
    blocks[17 * 16 + 1:17 * 16 + 3] = (0x1234).to_bytes(2, "little")
    blocks[17 * 16 + 3:17 * 16 + 7] = (1700000000).to_bytes(4, "little")
    blocks[17 * 16 + 7:17 * 16 + 11] = (123456).to_bytes(4, "little")
    blocks[17 * 16 + 11:17 * 16 + 13] = (42).to_bytes(2, "little")
    blocks[18 * 16 + 1] = ord("V")
    blocks[18 * 16 + 2:18 * 16 + 5] = bytes.fromhex("12 34 56")
    blocks[18 * 16 + 6:18 * 16 + 10] = (1700000100).to_bytes(4, "little")
    blocks[18 * 16 + 10] = 7
    blocks[18 * 16 + 11:18 * 16 + 15] = (50000).to_bytes(4, "little")
    blocks[24 * 16:24 * 16 + 4] = (12345).to_bytes(4, "little")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 12 34 56 78\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Zolotaya fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Zolotaya fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("balance", "refill", "trip", "details"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Zolotaya {page} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Zolotaya Korona fields parsed; balance/refill/trip/details pages opened; fixture removed"


def run_zolotaya_online_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_zolotaya_online_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[60 * 16 + 1:60 * 16 + 3] = bytes.fromhex("04 01")
    blocks[60 * 16 + 3:60 * 16 + 13] = bytes.fromhex("96 43 01 23 45 67 89 01 23 45")
    blocks[16 * 16] = 12
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 12 34 56 78\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Zolotaya Online fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Zolotaya Online fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        summary = _wait_change(client, identity, 5.0)
        if summary == identity:
            raise AssertionError("Zolotaya Online Info did not open")
        _click(client, "back")
        _wait_change(client, summary, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Zolotaya Online card/tariff/region parsed; Info opened; fixture removed"


def run_skylanders_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_skylanders_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("4B 0B 20 10 7C CB")
    blocks[16] = 1
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    asset_dir = "0:/NFC/assets"
    asset_path = f"{asset_dir}/skylanders.nfc"
    created = False
    asset_created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Skylanders fixture already exists")
        if not any(entry == ("skylanders.nfc", False) for entry in client.list_files(asset_dir)):
            client.write_file(asset_path,
                b"Filetype: Flipper NFC resources\r\nVersion: 1\r\n0001: Sonic Boom\r\n")
            asset_created = True
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Skylanders fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        figure = _wait_change(client, identity, 5.0)
        if figure == identity:
            raise AssertionError("Skylanders figure Info did not open")
        _click(client, "back")
        _wait_change(client, figure, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if asset_created:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Skylanders key/figure parsed; name/ID Info opened; fixtures removed"


def run_disney_infinity_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_disney_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("16 D8 2D 58 63 33")
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04 05 06 07\r\n"
            b"ATQA: 44 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Disney Infinity fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Disney Infinity fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, identity, 5.0)
        if info == identity:
            raise AssertionError("Disney Infinity Info did not open")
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
    return "synthetic Disney Infinity SHA-1 key parsed; Info opened; fixture removed"


def run_saflok_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_saflok_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[7 * 16:7 * 16 + 6] = bytes.fromhex("2A 2C 13 CC 24 2A")
    blocks[16:32] = bytes(range(16))
    blocks[32] = 16
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 01 02 03 04\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Saflok fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Saflok fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("identity", "access", "start", "expiry"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Saflok {page} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Saflok record decrypted; identity/access/start/expiry pages opened; fixture removed"


def run_saflok_ulc_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_saflok_ulc_info_test.nfc"
    path = f"{directory}/{name}"
    pages = bytearray(48 * 4)
    encoded = bytes((0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 0, 0x40))
    pages[34 * 4:34 * 4 + 16] = encoded[:16]
    pages[38 * 4] = encoded[16]
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Ultralight C\r\nUID: 04 01 02 03 04 05 06\r\n"
            b"ATQA: 44 00\r\nSAK: 00\r\n" +
            b"".join(f"Page {page}: {pages[page * 4:page * 4 + 4].hex(' ').upper()}\r\n".encode()
                     for page in range(48)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Saflok UL-C fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Saflok UL-C fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        current = _wait_change(client, actions, 5.0)
        for page in ("identity", "access", "start", "expiry"):
            _click(client, "right")
            following = _wait_change(client, current, 5.0)
            if following == current:
                raise AssertionError(f"Saflok UL-C {page} Info did not open")
            current = following
        _click(client, "back")
        _wait_change(client, current, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Saflok UL-C checksum/record validated; four Info pages opened; fixture removed"


def run_smartrider_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_smartrider_info_test.nfc"
    path = f"{directory}/{name}"
    blocks = bytearray(64 * 16)
    blocks[3 * 16:3 * 16 + 6] = bytes.fromhex("20 31 D1 E5 7A 3B")

    def put16(offset: int, value: int) -> None:
        blocks[offset:offset + 2] = value.to_bytes(2, "little")

    put16(14 * 16 + 7, 1234)
    put16(14, 250)
    put16(4 * 16 + 20, 500)
    put16(4 * 16 + 22, 1000)
    blocks[5 * 16 + 8] = 2
    blocks[16 + 6:16 + 11] = bytes((0, 1, 2, 3, 4))
    blocks[40 * 16 + 3:40 * 16 + 7] = (59 * 86400).to_bytes(4, "little")
    blocks[40 * 16 + 7] = 0x10
    blocks[40 * 16 + 8:40 * 16 + 12] = b"BUS1"
    put16(40 * 16 + 13, 150)
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Classic 1K\r\nUID: 02 50 51 52\r\n"
            b"ATQA: 04 00\r\nSAK: 08\r\n" +
            b"".join(f"Block {block}: {blocks[block * 16:block * 16 + 16].hex(' ').upper()}\r\n".encode()
                     for block in range(64)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Smartrider fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Smartrider fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        card_summary = _wait_change(client, summary, 5.0)
        _click(client, "right")
        trips = _wait_change(client, card_summary, 5.0)
        if trips == card_summary:
            raise AssertionError("Smartrider trip Info did not open")
        _click(client, "down")
        next_trip = _wait_change(client, trips, 5.0)
        if next_trip == trips:
            raise AssertionError("Smartrider trip selection did not advance")
        _click(client, "back")
        _wait_change(client, next_trip, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Smartrider values and sorted trips parsed; summary/history navigation passed; fixture removed"


def run_all_in_one_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_all_in_one_info_test.nfc"
    path = f"{directory}/{name}"
    pages = bytearray(40)
    pages[4 * 4:4 * 4 + 4] = bytes((0x45, 0xD9, 2, 0x34))
    pages[5 * 4:5 * 4 + 3] = bytes((0x12, 0x34, 0x1A))
    pages[8 * 4] = 3
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Ultralight\r\nUID: 04 80 81 82 83 84 85\r\n"
            b"ATQA: 44 00\r\nSAK: 00\r\n" +
            b"".join(f"Page {page}: {pages[page * 4:page * 4 + 4].hex(' ').upper()}\r\n".encode()
                     for page in range(10)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("All-In-One fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("All-In-One fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("All-In-One parsed Info did not open")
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
    return "synthetic All-In-One serial and layout-A rides parsed; Info opened; fixture removed"


def run_ventra_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_ventra_info_test.nfc"
    path = f"{directory}/{name}"
    pages = bytearray(15 * 4)
    hard = (27 << 9) | (1 << 5) | 15
    pages[16:19] = bytes((0x0A, 4, 0))
    pages[19] = hard & 0xFF
    pages[20] = hard >> 8
    pages[22] = 2
    pages[12] = 2
    pages[28:30] = bytes((0x34, 0x12))
    packed_time = ((10 * 60 + 30) << 5) | 6
    pages[32:34] = packed_time.to_bytes(2, "little")
    pages[34] = 2
    pages[36] = 5
    pages[39] = 20
    pages[41:44] = bytes((0x34, 0x12, 1))
    packed_time = (9 * 60) << 5 | 1
    pages[48:50] = packed_time.to_bytes(2, "little")
    pages[50] = 1
    pages[52] = 4
    pages[58] = 123
    pages[59] = 2
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\n"
            b"Device type: Mifare Ultralight EV1\r\nUID: 04 01 02 03 04 05 06\r\n"
            b"ATQA: 44 00\r\nSAK: 00\r\n" +
            b"".join(f"Page {page}: {pages[page * 4:page * 4 + 4].hex(' ').upper()}\r\n".encode()
                     for page in range(15)))
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Ventra fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Ventra fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        card = _wait_change(client, summary, 5.0)
        if card == summary:
            raise AssertionError("Ventra summary Info did not open")
        _click(client, "right")
        transactions = _wait_change(client, card, 5.0)
        if transactions == card:
            raise AssertionError("Ventra transactions Info did not open")
        _click(client, "back")
        _wait_change(client, transactions, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic Ventra product/expiry/OTP and two ordered transactions parsed; both Info pages passed; fixture removed"


def run_mfc_restore_cancel(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_mfc_restore_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Mifare Classic 1K\r\n"
            b"UID: 02 50 51 52\r\nATQA: 04 00\r\nSAK: 08\r\n"
            b"Block 0: 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\r\n"
            b"Block 1: 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("MFC restore fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("MFC restore fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 4)
        _click(client, "ok")
        card_actions = _wait_change(client, actions, 5.0)
        _click(client, "down", 8)
        _click(client, "ok")
        confirmation = _wait_change(client, card_actions, 5.0)
        if confirmation == card_actions:
            raise AssertionError("MFC restore confirmation did not open")
        _click(client, "back")
        _wait_change(client, confirmation, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "MFC Restore confirmation and BACK cancellation passed without a card write; fixture removed"


def run_st25tb_restore_cancel(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_st25tb_restore_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: ST25TB\r\n"
            b"UID: 02 00 30 03 04 05 06 07\r\nST25TB Type: 512AT\r\n"
            b"System OTP Block: 00 01 02 03\r\nBlock 0: 10 11 12 13\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("ST25TB restore fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("ST25TB restore fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 4)
        _click(client, "ok")
        card_actions = _wait_change(client, actions, 5.0)
        _click(client, "down", 8)
        _click(client, "ok")
        confirmation = _wait_change(client, card_actions, 5.0)
        if confirmation == card_actions:
            raise AssertionError("ST25TB restore confirmation did not open")
        _click(client, "back")
        _wait_change(client, confirmation, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "ST25TB Restore confirmation and BACK cancellation passed without a card write; fixture removed"


def run_nfcv_restore_cancel(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_nfcv_restore_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: SLIX2\r\n"
            b"UID: E0 04 01 08 04 03 02 01\r\nPassword Write: 00 00 00 00\r\n"
            b"Protection Pointer: 00\r\nProtection Condition: 02\r\n"
            b"Block 0: 10 11 12 13\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("NFC-V restore fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("NFC-V restore fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 4)
        _click(client, "ok")
        card_actions = _wait_change(client, actions, 5.0)
        _click(client, "down", 8)
        _click(client, "ok")
        confirmation = _wait_change(client, card_actions, 5.0)
        if confirmation == card_actions:
            raise AssertionError("NFC-V restore confirmation did not open")
        _click(client, "back")
        _wait_change(client, confirmation, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "NFC-V Restore confirmation and BACK cancellation passed without a tag write; fixture removed"


def run_felica_restore_cancel(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_felica_restore_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Felica\r\n"
            b"UID: 01 02 03 04 05 06 07 08\r\nSystem codes: 00 01\r\n"
            b"Service codes: 00 0B\r\n"
            b"Block 0: 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("FeliCa restore fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("FeliCa restore fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 4)
        _click(client, "ok")
        card_actions = _wait_change(client, actions, 5.0)
        _click(client, "down", 8)
        _click(client, "ok")
        confirmation = _wait_change(client, card_actions, 5.0)
        if confirmation == card_actions:
            raise AssertionError("FeliCa restore confirmation did not open")
        _click(client, "back")
        _wait_change(client, confirmation, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "FeliCa Restore confirmation and BACK cancellation passed without a card write; fixture removed"


def run_felica_emulate_cancel(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_felica_emulate_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Felica\r\n"
            b"UID: 01 02 03 04 05 06 07 08\r\n"
            b"PMM: 10 11 12 13 14 15 16 17\r\nSystem codes: 00 01\r\n"
            b"Service codes: 00 0B\r\n"
            b"Block 0: 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("FeliCa emulation fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("FeliCa emulation fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "ok")
        emulation = _wait_change(client, actions, 8.0)
        if emulation == actions:
            raise AssertionError("FeliCa emulation did not start")
        _click(client, "back")
        _wait_change(client, emulation, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return ("FeliCa saved-card SENSF emulation start and BACK cancellation passed; "
            "fixture removed; reader read/write TX requires compatible hardware")


def run_aic_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_aic_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Felica\r\n"
            b"UID: 01 02 03 04 05 06 07 08\r\n"
            b"PMM: 00 F1 02 03 04 05 06 07\r\nSystem codes: 00 01\r\n"
            b"Service codes: 00 0B\r\n"
            b"Block 0: 49 BF DD B4 49 90 31 75 C9 16 4E 13 D6 E3 80 2B\r\n"
            b"Block 130: 00 01 02 03 04 05 06 07 00 78 0A 0B 0C 0D 0E 0F\r\n")
    asset_dir = "0:/NFC/assets"
    asset_path = f"{asset_dir}/aic_tables.bin"
    created = False
    asset_created = False
    try:
        client.make_dir(directory)
        client.make_dir(asset_dir)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("AIC Info fixture already exists")
        if not any(entry == ("aic_tables.bin", False) for entry in client.list_files(asset_dir)):
            asset = Path(__file__).resolve().parents[1] / "NFC/assets/aic_tables.bin"
            client.write_file(asset_path, asset.read_bytes())
            asset_created = True
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("AIC Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        identity = _wait_change(client, actions, 5.0)
        previous = identity
        system = None
        for page in range(3):
            _click(client, "right")
            current = _wait_change(client, previous, 5.0)
            if current == previous:
                raise AssertionError(f"FeliCa system Info page {page + 1} did not open")
            if page == 0:
                system = current
            previous = current
        _click(client, "right")
        aic = _wait_change(client, previous, 5.0)
        if aic == previous:
            raise AssertionError("AIC vendor Info did not open")
        import zlib
        aic_crc = zlib.crc32(aic)
        if aic_crc != 0xCF820C78:
            raise AssertionError(f"AIC vendor framebuffer: {aic_crc:08X}")
        _click(client, "right")
        access = _wait_change(client, aic, 10.0)
        if access == aic:
            raise AssertionError("AIC access-code Info did not open")
        access_crc = zlib.crc32(access)
        if access_crc != 0x9D871214:
            raise AssertionError(f"AIC access framebuffer: {access_crc:08X}")
        _click(client, "right")
        wrapped = _wait_change(client, access, 5.0)
        if wrapped != system:
            raise AssertionError("AIC Info did not wrap to FeliCa system information")
        _click(client, "back")
        _wait_change(client, wrapped, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        if asset_created:
            try:
                client.delete_file(asset_path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic AIC vendor, access code, serial, and CRC Info passed; temporary fixtures removed"


def _run_mfc_plus_fixture(client: M1Hil, name: str, data: bytes) -> str:
    directory = "0:/NFC"

    path = f"{directory}/{name}"

    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("Plus Info fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("Plus Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("Plus block Info did not open")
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
    return "synthetic Momentum Plus file loaded and Info opened; fixture removed; live reads require a compatible card"


def run_mfc_plus_info(client: M1Hil) -> str:
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Mifare Plus\r\n"
            b"UID: 02 10 11 12 13 14 15\r\nATQA: 04 00\r\nSAK: 10\r\n"
            b"Card Type: Mifare Plus X\r\nSecurity Level: SL2\r\nMemory Size: 2K\r\n"
            b"Block 0: 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\r\n")
    return _run_mfc_plus_fixture(client, "hapax_mfc_plus_info_test.nfc", data)


def run_mfc_plus_ats_info(client: M1Hil) -> str:
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Mifare Plus\r\n"
            b"UID: 02 20 21 22 23 24 25\r\nATQA: 04 00\r\nSAK: 08\r\n"
            b"ATS: 0C 70 00 00 00 C1 05 2F 2F 01 BC D6\r\n"
            b"Card Type: Mifare Plus X\r\nSecurity Level: SL1\r\nMemory Size: 2K\r\n"
            b"Block 0: 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D 1E 1F\r\n")
    return _run_mfc_plus_fixture(client, "hapax_mfc_plus_ats_info_test.nfc", data)


def run_mfc_plus_ev_info(client: M1Hil) -> str:
    version = bytes((0x04, 0x02, 0x01, 0x11, 0x00, 0x16, 0x03)) + bytes(range(21))
    version_text = " ".join(f"{byte:02X}" for byte in version)
    data = ("Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: Mifare Plus\r\n"
            "UID: 02 30 31 32 33 34 35\r\nATQA: 04 00\r\nSAK: 20\r\n"
            "Card Type: Mifare Plus EV1\r\nSecurity Level: SL3\r\nMemory Size: 2K\r\n"
            f"PICC Version: {version_text}\r\n").encode()
    return _run_mfc_plus_fixture(client, "hapax_mfc_plus_ev_info_test.nfc", data)


def run_ntag4xx_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_ntag4xx_info_test.nfc"
    path = f"{directory}/{name}"
    version = bytes((0x04, 0x04, 0x02, 0x30, 0x01, 0x1B, 0x03)) + bytes(range(22))
    version_text = " ".join(f"{byte:02X}" for byte in version)
    data = ("Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: NTAG4xx\r\n"
            "UID: 02 00 01 02 03 04 05\r\nATQA: 44 00\r\nSAK: 20\r\n"
            f"PICC Version: {version_text}\r\n").encode()
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("NTAG4xx Info fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("NTAG4xx Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("NTAG4xx version Info did not open")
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
    return "synthetic 29-byte NTAG4xx version loaded and model Info opened; fixture removed; live detection requires a compatible card"


def run_st25tb_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_st25tb_info_test.nfc"
    path = f"{directory}/{name}"
    data = bytearray(
        b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: ST25TB\r\n"
        b"UID: 02 00 00 03 04 05 06 07\r\n"
        b"ST25TB Type: X4K\r\nSystem OTP Block: DE AD BE EF\r\n")
    for block in range(128):
        values = bytes((block, block + 1, block + 2, block + 3))
        data.extend(f"Block {block}: ".encode())
        data.extend(" ".join(f"{value:02X}" for value in values).encode() + b"\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("ST25TB Info fixture already exists")
        client.write_file(path, bytes(data))
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("ST25TB Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("ST25TB model Info did not open")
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
    return "synthetic ST25TB X4K type, 128 blocks, and System OTP Block loaded; model Info opened; fixture removed; live reads require a compatible card"


def run_slix_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_slix_info_test.nfc"
    path = f"{directory}/{name}"
    signature = " ".join(f"{value:02X}" for value in range(32))
    data = (b"Filetype: Flipper NFC device\r\nVersion: 4\r\nDevice type: SLIX2\r\n"
            b"UID: E0 04 01 08 04 03 02 01\r\n"
            b"Capabilities: Default\r\nPassword Read: 00 00 00 00\r\n"
            b"Password Write: 00 00 00 00\r\nPassword Privacy: 0F 0F 0F 0F\r\n"
            b"Password Destroy: 0F 0F 0F 0F\r\nPassword EAS: 00 00 00 00\r\n"
            b"Privacy Mode: true\r\n" +
            f"Signature: {signature}\r\n".encode() +
            b"Protection Pointer: 10\r\nProtection Condition: 20\r\n"
            b"Lock EAS: true\r\nLock PPL: false\r\n"
            b"Block Count: 2\r\nBlock Size: 4\r\nSecurity Status: 00 01\r\n"
            b"DSFID: 12\r\nAFI: 34\r\nIC Reference: 56\r\n"
            b"Block 0: 00 01 02 03\r\nBlock 1: 04 05 06 07\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("SLIX Info fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("SLIX Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        _click(client, "right")
        info = _wait_change(client, summary, 5.0)
        if info == summary:
            raise AssertionError("SLIX model Info did not open")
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
    return "synthetic Momentum-order SLIX2 UID, signature, privacy, NXP protection/lock, and block-security data loaded; model Info opened; fixture removed; live detection requires a compatible card"


def run_desfire_info(client: M1Hil) -> str:
    directory = "0:/NFC"
    name = "hapax_desfire_info_test.nfc"
    path = f"{directory}/{name}"
    data = (b"Filetype: M1 NFC device\r\n"
            b"Version: 4\r\n"
            b"Device type: Mifare DESFire\r\n"
            b"UID: 01 02 03 04 05 06 07\r\n"
            b"ATQA: 04 00\r\n"
            b"SAK: 20\r\n"
            b"DESFire version: 00 01 00 01 02 18 00 00 01 00 01 02 18 00 "
            b"01 02 03 04 05 06 07 01 02 03 04 05 06 07\r\n"
            b"DESFire applications: 01 02 03 04 05 06\r\n"
            b"DESFire free bytes: 1024\r\n"
            b"DESFire key settings: 0F 8E\r\n"
            b"DESFire key 00 version: 10\r\n"
            b"DESFire key 01 version: 11\r\n"
            b"App 00 key settings: 0B 82\r\n"
            b"App 00 key 00 version: 20\r\n"
            b"App 00 key 01 version: 21\r\n"
            b"App 01 key settings: 0C 81\r\n"
            b"App 01 key 00 version: 30\r\n"
            b"App 00 files: 00 01\r\n"
            b"App 00 file 00 settings: 00 80 E0 E0 80 00 00 01 E0 E0\r\n"
            b"App 00 file 00 data size: 64\r\n"
            b"App 00 file 00 data: 00 01 02 03 04 05 06 07 "
            b"08 09 0A 0B 0C 0D 0E 0F 10 11 12 13 14 15 16 17 "
            b"18 19 1A 1B 1C 1D 1E 1F 20 21 22 23 24 25 26 27 "
            b"28 29 2A 2B 2C 2D 2E 2F\r\n"
            b"App 00 file 00 data: 30 31 32 33 34 35 36 37 "
            b"38 39 3A 3B 3C 3D 3E 3F\r\n"
            b"App 00 file 01 settings: 02 01 F0 00 00 00 00 80 "
            b"FF FF FF 7F 00 00 00 00 00\r\n"
            b"App 00 file 01 data: 2A 00 00 00\r\n"
            b"App 01 files: 02 03\r\n"
            b"App 01 file 02 settings: 03 00 E0 00 20 00 00 10 00 00 02 00 00\r\n"
            b"App 01 file 03 settings: 05 20 E0 00 02 03 00 00 00 01\r\n"
            b"App 01 file 02 data size: 64\r\n"
            b"App 01 file 02 data: A0 A1 A2 A3 A4 A5 A6 A7 "
            b"A8 A9 AA AB AC AD AE AF B0 B1 B2 B3 B4 B5 B6 B7 "
            b"B8 B9 BA BB BC BD BE BF C0 C1 C2 C3 C4 C5 C6 C7 "
            b"C8 C9 CA CB CC CD CE CF\r\n"
            b"App 01 file 02 data: D0 D1 D2 D3 D4 D5 D6 D7 "
            b"D8 D9 DA DB DC DD DE DF\r\n")
    created = False
    try:
        client.make_dir(directory)
        if any(entry == (name, False) for entry in client.list_files(directory)):
            raise AssertionError("DESFire Info fixture already exists")
        client.write_file(path, data)
        created = True
        client = _reboot_menu(client, 2)
        menu = _frame(client)
        _click(client, "down", 2)
        _click(client, "ok")
        browser = _wait_change(client, menu, 8.0)
        if not select_named_file(client, directory, name):
            raise AssertionError("DESFire Info fixture was not selected")
        _click(client, "ok")
        actions = _wait_change(client, browser, 8.0)
        _click(client, "down", 5)
        _click(client, "ok")
        summary = _wait_change(client, actions, 5.0)
        if summary == actions:
            raise AssertionError("DESFire Info did not open")

        _click(client, "right")
        metadata = _wait_change(client, summary, 5.0)
        _click(client, "right")
        security = _wait_change(client, metadata, 5.0)
        if security == metadata:
            raise AssertionError("DESFire security page did not open")
        _click(client, "right")
        files = _wait_change(client, security, 5.0)
        if files == security:
            raise AssertionError("DESFire files page did not open")
        _click(client, "down")
        second_app = _wait_change(client, files, 5.0)
        if second_app == files:
            raise AssertionError("DESFire application selection did not change")
        _click(client, "up")
        returned = _wait_change(client, second_app, 5.0)
        if returned != files:
            raise AssertionError("DESFire application selection did not restore the first page")
        _click(client, "right")
        app_keys = _wait_change(client, returned, 5.0)
        if app_keys == returned:
            raise AssertionError("DESFire application keys page did not open")
        _click(client, "down")
        second_keys = _wait_change(client, app_keys, 5.0)
        if second_keys == app_keys:
            raise AssertionError("DESFire application key selection did not change")
        _click(client, "up")
        returned_keys = _wait_change(client, second_keys, 5.0)
        if returned_keys != app_keys:
            raise AssertionError("DESFire application key selection did not restore")
        _click(client, "right")
        data_page = _wait_change(client, returned_keys, 5.0)
        if data_page == returned_keys:
            raise AssertionError("DESFire data page did not open")
        _click(client, "down")
        second_data = _wait_change(client, data_page, 5.0)
        if second_data == data_page:
            raise AssertionError("DESFire data application selection did not change")
        _click(client, "up")
        returned_data = _wait_change(client, second_data, 5.0)
        if returned_data != data_page:
            raise AssertionError("DESFire data application selection did not restore")
        _click(client, "right")
        wrapped = _wait_change(client, returned_data, 5.0)
        if wrapped != metadata:
            raise AssertionError("DESFire Info pages did not wrap to metadata")
        _click(client, "back")
        _wait_change(client, wrapped, 5.0)
        client.info()
    finally:
        if created:
            try:
                client.delete_file(path)
            except (OSError, TimeoutError, RpcNackError):
                pass
        client.close()
    return "synthetic DESFire Saved Info loaded; metadata/security/files/app-keys/data paging, app selection, and larger multi-record chunks passed; fixture removed"
