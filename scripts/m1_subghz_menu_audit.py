#!/usr/bin/env python3
"""Exercise Sub-GHz menus without RF transmissions or destructive edits.

The default Add Manually coverage uses static and rolling-code representatives.
Set M1_SUBGHZ_FULL_ADD_MANUALLY=1 only for an explicitly requested full matrix.
"""

from __future__ import annotations

import os

import m1_ux_audit
from m1_hil import M1Hil
from m1_resume import log_pass, resume_targets, should_run
from m1_bt_menu_audit import _audit_path, _click, _frame, _reboot_menu, _title_crc
from m1_saved_item_audit import select_first_file
from m1_wifi_menu_audit import _wait_change, _wait_title


TOP_LEVEL_TARGETS = (
    ("Read", (0,), False),
    ("Read Raw", (1,), False),
    ("Saved", (2,), False),
    ("Playlist picker", (3,), False),
    ("Analyzer/Smart ID", (4, 0), False),
    ("Analyzer/Frequency Analyzer", (4, 1), False),
    ("Analyzer/Spectrum Analyzer", (4, 2), False),
    ("Analyzer/RSSI Meter", (4, 3), False),
    ("Analyzer/Freq Scanner", (4, 4), False),
    ("Analyzer/Proto Pirate Receiver", (4, 5, 0), False),
    ("Analyzer/Proto Pirate Sub Decode", (4, 5, 1), False),
    ("Analyzer/Proto Pirate Timing Tuner", (4, 5, 2), False),
    ("Analyzer/Proto Pirate Models DB", (4, 5, 3), False),
    ("Analyzer/Proto Pirate Remote Analyzer", (4, 5, 4), False),
    ("Analyzer/Proto Pirate Emulate (cancel)", (4, 5, 5), False),
    ("Analyzer/Proto Pirate Brute Force (cancel)", (4, 5, 6), False),
    ("POCSAG/FLEX", (5,), False),
    ("Restaurant Pager", (6,), False),
    ("TPMS", (7,), False),
    ("Weather Station", (8,), False),
    ("Brute Force (cancel)", (9,), False),
    ("Add Manually/Set Type", (10,), False),
    ("Remote picker", (11,), False),
    ("Bind/CAME Atomo", (12, 0), False),
    ("Bind/Nice FloR-S", (12, 1), False),
    ("Bind/Alutech AT-4N", (12, 2), False),
    ("Bind/DITEC GOL4", (12, 3), False),
    ("Bind/KingGates Stylo4k", (12, 4), False),
    ("Read/Config", (0,), True),
    ("Analyzer/Proto Pirate Receiver/Config", (4, 5, 0), True),
)

RECEIVER_CONFIG_TARGETS = (
    ("Restaurant Pager/Config", 6),
    ("TPMS/Config", 7),
    ("Weather Station/Config", 8),
)

SAVED_ACTIONS = (
    ("Saved/Send to Peer", 1),
    ("Saved/Info", 2),
    ("Saved/Rename", 3),
    ("Saved/Delete (cancel)", 4),
)

MORE_RAW_ACTIONS = (
    ("MoreRAW/Decode", 0),
    ("MoreRAW/Rename", 1),
    ("MoreRAW/Delete (cancel)", 2),
)

ADD_MANUALLY_TARGETS = tuple(
    (f"Add Manually/{label} editor (cancel)", index)
    for index, label in enumerate((
        "CAME Atomo 433", "Nice FloR-S 433", "Alutech AT-4N 433",
        "DITEC GOL4 433", "KingGates Stylo4k 433", "Princeton 433",
        "Princeton 315", "Nice FLO 12b", "Nice FLO 24b", "CAME 12bit",
        "CAME 24bit", "CAME 12b 868", "Linear 300", "Gate TX 433",
        "DoorHan 315", "DoorHan 433", "Holtek HT12X 433", "KeeLoq 433",
        "Star Line 433", "Jarolift 433",
    ))
)

REPRESENTATIVE_ADD_MANUALLY_TARGETS = (
    ADD_MANUALLY_TARGETS[0],
    ADD_MANUALLY_TARGETS[17],
)
KEELOQ_EDITOR_CHAIN = ("Set Button", "Set Counter", "Manufacturer Key")


def add_manually_targets() -> tuple[tuple[str, int], ...]:
    if os.environ.get("M1_SUBGHZ_FULL_ADD_MANUALLY") == "1":
        return ADD_MANUALLY_TARGETS
    return REPRESENTATIVE_ADD_MANUALLY_TARGETS


SKIPPED_RF = (
    "Playlist transmission",
    "Proto Pirate transmission/key recovery execution",
    "Restaurant action menu (requires captured pager)",
    "Saved Emulate",
    "Add Manually Transmitter",
    "Remote button transmission",
    "Bind step transmission",
    "Receiver Info/Save flow (requires decoded signal)",
)


def _read_raw_title(client: M1Hil) -> tuple[M1Hil, int]:
    client = _reboot_menu(client, 0)
    _click(client, "down")
    _click(client, "ok")
    return client, _title_crc(_frame(client))


_saved_browser_title = 0


def _select_saved(client: M1Hil, raw_title: int) -> str | None:
    global _saved_browser_title
    _click(client, "down", 2)
    _click(client, "ok")
    if not select_first_file(client):
        return None
    _saved_browser_title = _title_crc(_frame(client))
    _click(client, "ok")
    return "raw" if _title_crc(_frame(client)) == raw_title else "parsed"


def _run_saved_actions(client: M1Hil) -> tuple[M1Hil, list[str]]:
    skipped: list[str] = []
    client, raw_title = _read_raw_title(client)
    client = _reboot_menu(client, 0)
    kind = _select_saved(client, raw_title)
    if kind is None:
        skipped.extend(("Saved actions (no saved file)", "MoreRAW actions (no saved file)"))
        return client, skipped
    if kind == "raw":
        skipped.append("Saved actions (first file is RAW; parsed actions skipped)")

    if kind == "parsed":
        for label, selection in resume_targets(SAVED_ACTIONS):
            print(f"RUN  {label}", flush=True)
            if selection != 1:
                client = _reboot_menu(client, 0)
                if _select_saved(client, raw_title) != "parsed":
                    raise AssertionError("parsed saved file layout changed during the audit")
            if selection == 4:
                _click(client, "down", selection)
                _click(client, "ok")
                m1_ux_audit.observe(_frame(client))
                _click(client, "back")
                _frame(client)
            else:
                _audit_path(client, (selection,), False, 8.0,
                            reentry=False, ancestor_titles=(_saved_browser_title,))
            log_pass(label)
        skipped.append("MoreRAW actions (first file is parsed, not RAW)")

    if kind == "raw":
        for label, selection in resume_targets(MORE_RAW_ACTIONS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 0)
            if _select_saved(client, raw_title) != "raw":
                raise AssertionError("RAW saved file layout changed during MoreRAW")
            before = _frame(client)
            _click(client, "right")
            more = _wait_change(client, before, 3.0)
            if more == before:
                raise AssertionError("MoreRAW did not open for the RAW file")
            if selection == 2:
                _click(client, "down", selection)
                _click(client, "ok")
                m1_ux_audit.observe(_frame(client))
                _click(client, "back")
                _frame(client)
            else:
                _audit_path(client, (selection,), False, 8.0, reentry=False)
            log_pass(label)
    return client, skipped


def _run_keeloq_editor_chain(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 0)
    _click(client, "down", 10)
    _click(client, "ok")
    _click(client, "down", 17)
    _click(client, "ok")
    _frame(client)
    for label in KEELOQ_EDITOR_CHAIN:
        pending = should_run(f"Add Manually/{label} (cancel)")
        if pending:
            print(f"RUN  Add Manually/{label} (cancel)", flush=True)
        _click(client, "ok")
        m1_ux_audit.observe(_frame(client))
        if pending:
            log_pass(f"Add Manually/{label} (cancel)")
    return client


PROTOCOL_FILTER_TITLE_CRC = 0x178A5794


def _protocol_filter_title_crc(frame: bytes) -> int:
    if len(frame) != 1024:
        return 0
    normalized = bytearray(frame)
    for y in range(10):
        for x in range(68, 74):
            normalized[x + (y // 8) * 128] &= ~(1 << (y % 8))
    return _title_crc(bytes(normalized))


def _audit_protocol_filter(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 0)
    _click(client, "ok")
    _click(client, "left")
    _click(client, "down", 12)
    _click(client, "ok")
    if _protocol_filter_title_crc(_frame(client)) != PROTOCOL_FILTER_TITLE_CRC:
        raise AssertionError("Protocol Filter destination identity mismatch")
    _click(client, "back")
    _frame(client)
    return client


def _audit_receiver_config(client: M1Hil, selection: int) -> M1Hil:
    client = _reboot_menu(client, 0)
    menu = _frame(client)
    _click(client, "ok")
    read = _wait_change(client, menu, 8.0)
    _click(client, "left")
    config = _wait_change(client, read, 8.0)
    config_title = _title_crc(config)
    if config_title in (_title_crc(menu), _title_crc(read)):
        raise AssertionError("Read Config did not open")

    client = _reboot_menu(client, 0)
    menu_title = _title_crc(_frame(client))
    _click(client, "down", selection)
    menu = _frame(client)
    _click(client, "ok")
    receiver = _wait_change(client, menu, 8.0)
    if _title_crc(receiver) in (menu_title, config_title):
        raise AssertionError("receiver did not open")

    for visit in range(2):
        _click(client, "left")
        config = _wait_title(client, config_title, 8.0)
        m1_ux_audit.observe(config)
        if visit == 0:
            # Ten UPs reaches Modulation with or without hidden config rows.
            _click(client, "up", 10)
            original = _wait_change(client, config, 8.0)
            if original == config:
                raise AssertionError("Config modulation row did not open")
            # Weather Station scans modulation automatically, so its row is
            # intentionally non-editable; the other receivers retain a picker.
            if selection != 8:
                try:
                    _click(client, "right")
                    changed = _wait_change(client, original, 8.0)
                    if changed == original:
                        raise AssertionError("Config modulation did not cycle")
                finally:
                    _click(client, "left")
                if _wait_change(client, changed, 8.0) != original:
                    raise AssertionError("Config modulation was not restored")
            config = original

        _click(client, "back")
        receiver = _wait_change(client, config, 8.0)
        if _title_crc(receiver) in (menu_title, config_title):
            raise AssertionError("BACK did not return to receiver")
        _click(client, "back")
        menu = _wait_title(client, menu_title, 8.0)
        if visit == 0:
            _click(client, "ok")
            receiver = _wait_change(client, menu, 8.0)
            if _title_crc(receiver) in (menu_title, config_title):
                raise AssertionError("receiver re-entry failed")
    return client


def _audit_pager_config(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 0)
    _click(client, "down", 5)
    _click(client, "ok")
    _click(client, "ok")
    m1_ux_audit.observe(_frame(client))
    _click(client, "back")
    _click(client, "down", 2)
    _click(client, "ok")
    m1_ux_audit.observe(_frame(client))
    _click(client, "down")
    _click(client, "right")
    _click(client, "down", 2)
    _click(client, "right", 2)
    _click(client, "down")
    _click(client, "right", 3)
    _click(client, "back")
    _frame(client)
    _click(client, "back")
    return client


def _audit_pager_tx_review(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 0)
    _click(client, "down", 5)
    _click(client, "ok")
    _click(client, "down")
    _click(client, "ok")
    m1_ux_audit.observe(_frame(client))
    _click(client, "down", 6)
    _click(client, "ok")
    m1_ux_audit.observe(_frame(client))
    _click(client, "left")
    _click(client, "back")
    return client


def run(client: M1Hil) -> str:
    skipped = list(SKIPPED_RF) + ["SignalSettings (requires compatible saved file)"]
    manual_targets = add_manually_targets()
    try:
        for label, path, config in resume_targets(TOP_LEVEL_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 0)
            if config:
                for selection in path:
                    if selection:
                        _click(client, "down", selection)
                    _click(client, "ok")
                _click(client, "left")
                m1_ux_audit.observe(_frame(client))
                _click(client, "back")
                _click(client, "back")
            else:
                _audit_path(client, path, False, 8.0)
            log_pass(label)

        if should_run("Read/Config/Protocol Filter"):
            print("RUN  Read/Config/Protocol Filter", flush=True)
            client = _audit_protocol_filter(client)
            log_pass("Read/Config/Protocol Filter")

        for label, selection in resume_targets(RECEIVER_CONFIG_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _audit_receiver_config(client, selection)
            log_pass(label)

        if should_run("POCSAG/FLEX Config"):
            print("RUN  POCSAG/FLEX Config", flush=True)
            client = _audit_pager_config(client)
            log_pass("POCSAG/FLEX Config")

        if should_run("POCSAG/FLEX TX review (cancel)"):
            print("RUN  POCSAG/FLEX TX review (cancel)", flush=True)
            client = _audit_pager_tx_review(client)
            log_pass("POCSAG/FLEX TX review (cancel)")

        for label, selection in resume_targets(manual_targets):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 0)
            _audit_path(client, (10, selection), False, 8.0)
            log_pass(label)

        client = _run_keeloq_editor_chain(client)

        client, saved_skipped = _run_saved_actions(client)
        skipped.extend(saved_skipped)
    finally:
        client.close()

    completed = (len(TOP_LEVEL_TARGETS) + len(RECEIVER_CONFIG_TARGETS) +
                 3 + len(manual_targets) +
                 len(KEELOQ_EDITOR_CHAIN))
    if not any(item.startswith("Saved actions") for item in skipped):
        completed += len(SAVED_ACTIONS)
    if not any(item.startswith("MoreRAW actions") for item in skipped):
        completed += len(MORE_RAW_ACTIONS)
    summary = f"{completed} destinations responsive"
    if skipped:
        summary += f"; skipped: {', '.join(skipped)}"
    return summary
