#!/usr/bin/env python3
"""Exercise remaining non-Sub-GHz menus without executing user content."""

from __future__ import annotations

import time

import m1_ux_audit
from m1_hil import M1Hil, connect
from m1_resume import log_pass, resume_targets, should_run
from m1_bt_menu_audit import (
    _audit_path, _click, _frame, _open_apps_menu, _reboot_main, _reboot_menu,
    _title_crc,
)
from m1_saved_item_audit import select_first_file
from m1_settings_menu_audit import (
    MEDIUM_TEXT_SIZE_ROW_CRC, _open_lcd_row, _reboot_settings,
)
from m1_text_scroll_audit import _selected_row_crc, _set_text_size
from m1_wifi_menu_audit import _wait_change, _wait_title


IR_TARGETS = (
    ("Infrared/Universal/TV", (0, 0), False),
    ("Infrared/Universal/AC", (0, 1), False),
    ("Infrared/Universal/Audio", (0, 2), False),
    ("Infrared/Universal/Projector", (0, 3), False),
    ("Infrared/Universal/Fan", (0, 4), False),
    ("Infrared/Universal/LED", (0, 5), False),
    ("Infrared/Universal/Blu-ray/DVD", (0, 6), False),
    ("Infrared/Universal/Monitor", (0, 7), False),
    ("Infrared/Universal/Digital Sign", (0, 8), False),
    ("Infrared/Universal/Browse IRDB", (0, 9), False),
    ("Infrared/Universal/Search IRDB", (0, 10), False),
    ("Infrared/Universal/Learned", (0, 11), False),
    ("Infrared/Universal/Create Remote", (0, 12), False),
    ("Infrared/Universal/Favorites", (0, 13), False),
    ("Infrared/Universal/Recent", (0, 14), False),
    ("Infrared/Learn", (1,), False),
    ("Infrared/Replay", (2,), False),
    ("Infrared/Custom Remote", (3,), False),
    ("Infrared/ESL/Broadcast", (4, 0), False),
    ("Infrared/ESL/Target", (4, 1), False),
    ("Infrared/Debug RX", (5,), False),
)

GPIO_TARGETS = (
    ("GPIO/GPIO Control", (0,), True),
    ("GPIO/3.3V power", (1,), True),
    ("GPIO/5V power", (2,), True),
    ("GPIO/USB-UART bridge", (3,), False),
    ("GPIO/Signal Gen", (4,), False),
)

GAMES_TARGETS = ()


IR_SAVED_ACTIONS = (
    ("Infrared/Replay/Send to Peer", 1),
    ("Infrared/Replay/Info", 2),
    ("Infrared/Replay/Rename (cancel)", 3),
    ("Infrared/Replay/Delete (cancel)", 4),
)

CUSTOM_REMOTE_ACTIONS = (
    ("Infrared/Custom Remote/New Button (cancel)", 0),
    ("Infrared/Custom Remote/Rename Remote (cancel)", 1),
    ("Infrared/Custom Remote/Delete Remote (cancel)", 2),
)

CUSTOM_BUTTON_ACTIONS = (
    ("Infrared/Custom Button/Rename (cancel)", 1),
    ("Infrared/Custom Button/Move (cancel)", 2),
    ("Infrared/Custom Button/Delete (cancel)", 3),
)


def _open_ir_saved(client: M1Hil) -> tuple[M1Hil, bool, int]:
    client = _reboot_menu(client, 3)
    _click(client, "down", 2)
    _click(client, "ok")
    if not select_first_file(client):
        return client, False, 0
    _click(client, "ok")
    command_title = _title_crc(_frame(client))
    _click(client, "left")
    _frame(client)
    return client, True, command_title


def _run_ir_saved_actions(client: M1Hil) -> tuple[M1Hil, int, list[str]]:
    client, present, command_title = _open_ir_saved(client)
    if not present:
        return client, 0, ["Infrared saved-file actions (no saved file)"]
    for label, selection in resume_targets(IR_SAVED_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client, present, command_title = _open_ir_saved(client)
        if not present:
            raise AssertionError("saved IR file disappeared during the audit")
        if selection == 4:
            _click(client, "down", selection)
            _click(client, "ok")
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
        else:
            _audit_path(client, (selection,), False, 8.0, reentry=False,
                        ancestor_titles=(command_title,))
        log_pass(label)
    return client, len(IR_SAVED_ACTIONS), []


def _select_custom_remote(client: M1Hil, name: str) -> None:
    files = [entry for entry, is_dir in client.list_files("0:/IR/Custom") if not is_dir]
    selected = files.index(name) + 1
    _click(client, "down", selected)


def run_ir_custom_move(client: M1Hil, artifacts=None) -> str:
    del artifacts
    path = "0:/IR/Custom/_hil_move.ir"
    owned = False
    try:
        client.make_dir("0:/IR")
        client.make_dir("0:/IR/Custom")
        if any(name == path.rsplit("/", 1)[1]
               for name, is_dir in client.list_files("0:/IR/Custom") if not is_dir):
            raise AssertionError("reserved IR move fixture already exists")
        data = b"Filetype: IR signals file\nVersion: 1\n"
        for index in range(3):
            data += (f"\n#\nname: Sig{index}\ntype: parsed\nprotocol: NEC\n"
                     f"address: 0{index} 00 00 00\ncommand: 0{index + 1} 00 00 00\n").encode()
        client.write_file(path, data)
        owned = True
        client = _open_custom_root(client)
        _select_custom_remote(client, "_hil_move.ir")
        _click(client, "ok")
        _click(client, "down", 3)
        _click(client, "ok")
        _click(client, "down", 2)
        _click(client, "ok")
        _click(client, "down", 2)
        _click(client, "ok")
        _frame(client)
        converted = client.read_file(path)
        import re
        names = re.findall(rb"name: (\S+)", converted)
        if names != [b"Sig1", b"Sig2", b"Sig0"]:
            raise AssertionError("IR button move produced the wrong order")
        _click(client, "down", 3)
        _click(client, "ok")
        client.request(0x20, {0x06}, payload=b"\x00", timeout=10)
        try:
            time.sleep(0.4)
        finally:
            client.request(0x21, {0x06}, payload=b"\x00", timeout=10)
        _frame(client)
        _click(client, "back")
    finally:
        if owned:
            client.delete_file(path)
    return "Custom Remote first-to-last move, held Send release, file order, and cleanup passed"


def run_ir_learn_cancel(client: M1Hil, artifacts=None) -> str:
    del artifacts
    for _attempt in range(2):
        client = _reboot_menu(client, 3)
        _click(client, "down")
        _click(client, "ok")
        _frame(client)
        _click(client, "back")
        _frame(client)
    return "Infrared Learn entry/cancel/re-entry passed; live RAW capture needs a remote fixture"


def run_ir_debug_rx(client: M1Hil, artifacts=None) -> str:
    del artifacts
    for _attempt in range(2):
        client = _reboot_menu(client, 3)
        _click(client, "down", 5)
        _click(client, "ok")
        m1_ux_audit.observe(_frame(client))
        client.info()
        _click(client, "back")
        _frame(client)
    client.info()
    return "Infrared Debug RX entry/BACK/re-entry and RPC health passed; live capture needs a remote fixture"


def _open_custom_root(client: M1Hil) -> M1Hil:
    client = _reboot_menu(client, 3)
    _click(client, "down", 3)
    _click(client, "ok")
    _frame(client)
    return client


def _custom_new_remote_vkb(client: M1Hil) -> bytes:
    before = _frame(client)
    _click(client, "ok")
    keyboard = _wait_change(client, before, 4.0)
    _click(client, "back")
    _frame(client)
    return keyboard


def _open_custom_remote(client: M1Hil) -> tuple[M1Hil, bool]:
    client = _open_custom_root(client)
    keyboard = _custom_new_remote_vkb(client)
    before = _frame(client)
    _click(client, "down")
    _click(client, "ok")
    current = _wait_change(client, before, 4.0)
    if _title_crc(current) == _title_crc(keyboard):
        _click(client, "back")
        _frame(client)
        return client, False
    return client, True


def _open_custom_button_actions(client: M1Hil) -> tuple[M1Hil, bool]:
    client, present = _open_custom_remote(client)
    if not present:
        raise AssertionError("custom remote disappeared during the audit")
    before = _frame(client)
    _click(client, "ok")
    capture = _wait_change(client, before, 4.0)
    capture_title = _title_crc(capture)
    _click(client, "back")
    before = _frame(client)
    _click(client, "down", 3)
    _click(client, "ok")
    actions = _wait_change(client, before, 4.0)
    if _title_crc(actions) == capture_title:
        _click(client, "back")
        _frame(client)
        return client, False
    return client, True


def _run_custom_actions(client: M1Hil) -> tuple[M1Hil, int, list[str]]:
    skipped: list[str] = []
    if should_run("Infrared/Custom Remote/New Remote (cancel)"):
        print("RUN  Infrared/Custom Remote/New Remote (cancel)", flush=True)
        client = _open_custom_root(client)
        keyboard = _custom_new_remote_vkb(client)
        m1_ux_audit.observe(keyboard)
        log_pass("Infrared/Custom Remote/New Remote (cancel)")

    client, present = _open_custom_remote(client)
    if not present:
        return client, 1, ["Custom remote/button actions (no saved remote)"]
    for label, selection in resume_targets(CUSTOM_REMOTE_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client, present = _open_custom_remote(client)
        if not present:
            raise AssertionError("custom remote disappeared during the audit")
        if selection == 2:
            _click(client, "down", selection)
            _click(client, "ok")
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
        else:
            _audit_path(client, (selection,), False, 8.0)
        log_pass(label)

    client, button_present = _open_custom_button_actions(client)
    if not button_present:
        skipped.append("Custom button actions (no saved button)")
        return client, 1 + len(CUSTOM_REMOTE_ACTIONS), skipped
    for label, selection in resume_targets(CUSTOM_BUTTON_ACTIONS):
        print(f"RUN  {label}", flush=True)
        client, button_present = _open_custom_button_actions(client)
        if not button_present:
            raise AssertionError("custom button disappeared during the audit")
        if selection == 2:
            _click(client, "down", selection)
            _click(client, "ok")
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
        else:
            _audit_path(client, (selection,), False, 8.0)
        log_pass(label)
    return client, 1 + len(CUSTOM_REMOTE_ACTIONS) + len(CUSTOM_BUTTON_ACTIONS), skipped


def _audit_gpio_control(client: M1Hil) -> None:
    expected_title = _title_crc(_frame(client))
    for _attempt in range(2):
        _click(client, "ok")
        _wait_title(client, expected_title, 4.0)
        m1_ux_audit.observe(_frame(client))
        client.info()


def _audit_power_toggle(client: M1Hil, selection: int) -> None:
    original = _frame(client)
    _click(client, "down", selection)
    _click(client, "ok")
    changed = _wait_change(client, original, 4.0)
    if changed == original:
        raise AssertionError("power rail did not toggle")
    m1_ux_audit.observe(changed)
    _click(client, "ok")
    restored = _wait_change(client, changed, 4.0)
    _click(client, "up", selection)
    restored = _wait_change(client, restored, 4.0)
    if restored != original:
        raise AssertionError("power rail was not restored to its original state")


def _reconnect(client: M1Hil) -> M1Hil:
    port = client.port.port
    baud = client.port.baudrate
    client.close()
    return connect(port, baud, timeout=20)


def _audit_uart_bridge(client: M1Hil) -> M1Hil:
    try:
        parent = _frame(client)
        parent_title = _title_crc(parent)
        for attempt in range(2):
            if attempt == 0:
                _click(client, "down", 3)
            _click(client, "ok")
            current = _wait_change(client, parent, 8.0)
            m1_ux_audit.observe(current)
            _click(client, "back")
            client = _reconnect(client)
            _wait_title(client, parent_title, 4.0)
        return client
    except Exception:
        client.close()
        raise


SLOT_ACTION_ANIMATION = "Infrared/Universal/Create Remote/Slot action animation"


def _audit_slot_action_animation(client: M1Hil) -> M1Hil:
    client = _reboot_settings(client)
    original = _open_lcd_row(client, 7)
    original_crc = _selected_row_crc(original)
    _click(client, "back")
    try:
        client = _set_text_size(client, MEDIUM_TEXT_SIZE_ROW_CRC)
        client = _reboot_menu(client, 3)
        _click(client, "ok")
        _click(client, "down", 12)
        _click(client, "ok")
        _click(client, "ok")
        _click(client, "ok")
        initial = _frame(client)
        animated = _wait_change(client, initial, 4.0)
        if animated == initial:
            raise AssertionError("slot-action label did not animate in Medium")
        m1_ux_audit.observe(initial)
        m1_ux_audit.observe(animated)
        _click(client, "back")
        _click(client, "back")
    finally:
        client = _set_text_size(client, original_crc)
    return client


def run(client: M1Hil) -> str:
    skipped = [
        "External app/script execution",
        "IR Send All/Send and ESL transmit commands",
        "Create Remote save",
    ]
    extra_completed = 0
    try:
        for label, path, repeat in resume_targets(IR_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 3)
            _audit_path(client, path, False, 8.0)
            log_pass(label)
        if should_run(SLOT_ACTION_ANIMATION):
            print(f"RUN  {SLOT_ACTION_ANIMATION}", flush=True)
            client = _audit_slot_action_animation(client)
            extra_completed += 1
            log_pass(SLOT_ACTION_ANIMATION)
        client, completed, action_skips = _run_ir_saved_actions(client)
        extra_completed += completed
        skipped.extend(action_skips)
        client, completed, action_skips = _run_custom_actions(client)
        extra_completed += completed
        skipped.extend(action_skips)

        for label, path, repeat in resume_targets(GPIO_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 4)
            if path == (0,):
                _audit_gpio_control(client)
            elif path in ((1,), (2,)):
                _audit_power_toggle(client, path[0])
            elif path == (3,):
                client = _audit_uart_bridge(client)
            else:
                _audit_path(client, path, False, 8.0)
                if repeat:
                    _audit_path(client, path, False, 8.0)
            log_pass(label)

        for label, path, _repeat in resume_targets(GAMES_TARGETS):
            print(f"RUN  {label}", flush=True)
            client = _reboot_menu(client, 8)
            _audit_path(client, path, False, 8.0)
            log_pass(label)

        if should_run("BadUSB script picker"):
            print("RUN  BadUSB script picker", flush=True)
            client = _reboot_menu(client, 7)
            m1_ux_audit.observe(_frame(client))
            _click(client, "back")
            _frame(client)
            log_pass("BadUSB script picker")

        if should_run("Apps browser"):
            print("RUN  Apps browser", flush=True)
            client = _reboot_main(client)
            if _open_apps_menu(client):
                m1_ux_audit.observe(_frame(client))
                _click(client, "back")
                _frame(client)
                log_pass("Apps browser")
            else:
                skipped.append("Apps menu (no external apps installed)")
                print("SKIP Apps menu (not present)", flush=True)
    finally:
        client.close()

    completed = len(IR_TARGETS) + len(GPIO_TARGETS) + len(GAMES_TARGETS) + 1 + extra_completed
    if not any(item.startswith("Apps menu") for item in skipped):
        completed += 1
    summary = f"{completed} destinations responsive"
    if skipped:
        summary += f"; skipped: {', '.join(skipped)}"
    return summary
