#!/usr/bin/env python3
"""Tests for single-device HIL reporting; no hardware is accessed."""

import argparse
import pathlib
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
import m1_hil as driver  # noqa: E402
import m1_hil_test as hil  # noqa: E402
import m1_bt_menu_audit as bt_audit  # noqa: E402
import m1_misc_menu_audit as misc_audit  # noqa: E402
import m1_nfc_menu_audit as nfc_audit  # noqa: E402
import m1_rfid_menu_audit as rfid_audit  # noqa: E402
import m1_resume  # noqa: E402
import m1_saved_item_audit as saved_audit  # noqa: E402
import m1_settings_menu_audit as settings_audit  # noqa: E402
import m1_subghz_menu_audit as subghz_audit  # noqa: E402
import m1_tx_menu_audit as tx_audit  # noqa: E402
import m1_ux_audit  # noqa: E402
import m1_wifi_menu_audit as wifi_audit  # noqa: E402


class TestRegistry(unittest.TestCase):
    def test_ids_are_unique_and_self_descriptive(self):
        ids = [case.test_id for case in hil.CASES]
        self.assertEqual(len(ids), len(set(ids)))
        for case in hil.CASES:
            self.assertRegex(case.test_id, r"^[a-z0-9]+(?:-[a-z0-9]+)*$")
            self.assertTrue(case.title)

    def test_active_ble_spam_is_opt_in_only(self):
        default_ids = {case.test_id for case in hil.select_cases(hil.CASES, None)}
        self.assertNotIn("ble-spam", default_ids)
        self.assertNotIn("tx-menu-audit", default_ids)
        self.assertNotIn("subghz-flex4-tx-rx", default_ids)
        self.assertNotIn("c3-firmware-flash", default_ids)
        self.assertEqual(len(hil.CASES) - len(hil.OPT_IN_CASE_IDS), len(default_ids))
        explicit_ids = {case.test_id for case in hil.select_cases(hil.CASES, ["ble-spam"])}
        self.assertEqual({"ble-spam"}, explicit_ids)
        tx_ids = {case.test_id for case in hil.select_cases(hil.CASES, ["tx-menu-audit"])}
        self.assertEqual({"tx-menu-audit"}, tx_ids)

    def test_tx_transmitter_handoff_limitation_is_explicit(self):
        self.assertEqual((), tx_audit.SUBGHZ_TX)
        self.assertIn("Add Manually transmitter handoff", tx_audit.SKIPPED[0])

    def test_pr_template_requires_targeted_hil_selection(self):
        template = (pathlib.Path(__file__).resolve().parents[1] /
                    ".github" / "PULL_REQUEST_TEMPLATE.md").read_text(encoding="utf-8")
        self.assertIn("--test <case-id> --update-pr", template)
        self.assertIn("unfiltered/full regression", template)
        self.assertIn("`<case-id>` — NOT RUN", template)
        self.assertNotIn("`wifi-airtime` — NOT RUN", template)
        self.assertNotIn("`ble-signal-finder` — NOT RUN", template)

    def test_every_top_level_menu_has_registered_recursive_audit(self):
        expected = {
            "wifi-menu-audit", "bluetooth-menu-audit", "rfid-menu-audit",
            "nfc-menu-audit", "settings-menu-audit", "misc-menu-audit",
            "subghz-menu-audit",
        }
        registered = {case.test_id for case in hil.CASES}
        self.assertTrue(expected.issubset(registered))
        guide = (pathlib.Path(__file__).resolve().parents[1] /
                 "documentation" / "hil_menu_coverage.md").read_text(encoding="utf-8")
        for test_id in expected:
            self.assertIn(f"`{test_id}`", guide)
        for menu in ("Sub-GHz", "RFID", "NFC", "Infrared", "GPIO/CAN",
                     "Games", "BadUSB", "Apps", "WiFi", "Bluetooth", "Settings"):
            self.assertIn(menu, guide)

    def test_external_game_app_case_is_registered(self):
        case = next(case for case in hil.CASES if case.test_id == "external-game-apps")
        self.assertEqual("External game app launch and exit lifecycle", case.title)
        self.assertIs(case.run, hil.run_external_game_apps)

    def test_wifi_audit_covers_the_static_scene_tree(self):
        self.assertEqual(49, len(wifi_audit.TOP_LEVEL_TARGETS))
        self.assertEqual(2, len(wifi_audit.TARGET_ACTIONS))
        self.assertEqual(5, len(wifi_audit.NETSCAN_ACTIONS))
        labels = [label for label, _path in wifi_audit.TOP_LEVEL_TARGETS]
        self.assertEqual(len(labels), len(set(labels)))
        for _label, path in wifi_audit.TOP_LEVEL_TARGETS:
            self.assertIn(path[0], range(7))
        self.assertIn(("General/Boot WiFi", (6, 13)), wifi_audit.TOP_LEVEL_TARGETS)
        self.assertIn("wifi-boot-autoconnect", {case.test_id for case in hil.CASES})

    def test_path_selection_retries_a_dropped_down_event(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_frame", return_value=b"before"),
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=[b"before", b"after"]),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            wifi_audit._move_selection(client, 1)
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "down")))

    def test_send_capture_without_peer_or_file_is_an_explicit_skip(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_frame", return_value=b"root"),
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=[b"peer", b"picker", b"picker"]),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            result, started = wifi_audit._audit_send_capture(client, 0)
        self.assertIs(client, result)
        self.assertFalse(started)
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "back")))

    def test_send_capture_active_transfer_is_cancelled_safely(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_frame", return_value=b"root"),
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=[b"peer", b"picker", b"progress", b"picker"]),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            result, started = wifi_audit._audit_send_capture(client, 1)
        self.assertIs(client, result)
        self.assertTrue(started)
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))

    def test_wifi_boot_toggle_case_restores_persisted_state(self):
        original = b"original-row"
        changed = b"changed-row"
        client = mock.MagicMock()
        rebooted = mock.MagicMock()

        with (
            mock.patch.object(wifi_audit, "_check_saved_network_hint"),
            mock.patch.object(wifi_audit, "_select_boot_wifi_row",
                              side_effect=((7, original), (7, changed))) as select,
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=(changed, original)),
            mock.patch.object(wifi_audit, "_title_crc", return_value=123),
            mock.patch.object(wifi_audit, "_reboot_wifi", return_value=rebooted),
            mock.patch.object(wifi_audit, "_wait_title") as wait_title,
            mock.patch.object(wifi_audit, "_wait_main_menu") as wait_main,
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            result = wifi_audit.run_boot_autoconnect_toggle(client)

        self.assertIn("persisted across reboot", result)
        self.assertEqual([mock.call(client, 6, 10), mock.call(rebooted)],
                         select.call_args_list)
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(1, click.call_args_list.count(mock.call(rebooted, "ok")))
        self.assertEqual(1, wait_title.call_count)
        wait_main.assert_called_once_with(rebooted, 5.0)
        rebooted.close.assert_called_once_with()

    def test_wifi_hint_check_leaves_wifi_menu_with_remembered_selections(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_open_wifi", return_value=7),
            mock.patch.object(wifi_audit, "_frame", return_value=b"wifi"),
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=(b"general", b"selected", b"saved")),
            mock.patch.object(wifi_audit, "_title_crc", return_value=8),
            mock.patch.object(wifi_audit, "_header_hint_visible", return_value=True),
            mock.patch.object(wifi_audit, "_wait_title"),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            wifi_audit._check_saved_network_hint(client)
        self.assertEqual([
            mock.call(client, "down", 6), mock.call(client, "ok"),
            mock.call(client, "down", 10), mock.call(client, "ok"),
            mock.call(client, "back"), mock.call(client, "back"),
        ], click.call_args_list)

    def test_subghz_receiver_config_reverses_cycle_on_failure(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_frame", return_value=b"menu"),
            mock.patch.object(subghz_audit, "_title_crc", side_effect=lambda f: f),
            mock.patch.object(subghz_audit, "_wait_change",
                              side_effect=(b"read", b"config", b"receiver",
                                           b"selected", b"selected")),
            mock.patch.object(subghz_audit, "_wait_title", return_value=b"config"),
            mock.patch.object(subghz_audit, "_click") as click,
            mock.patch.object(subghz_audit.m1_ux_audit, "observe"),
        ):
            with self.assertRaisesRegex(AssertionError, "did not cycle"):
                subghz_audit._audit_receiver_config(client, 6)
        self.assertEqual([mock.call(client, "right"), mock.call(client, "left")],
                         click.call_args_list[-2:])

    def test_wifi_boot_selector_handles_remembered_and_rebooted_selections(self):
        for wifi_selection, general_selection in ((6, 10), (0, 0)):
            with self.subTest(wifi=wifi_selection, general=general_selection):
                state = {"scene": "wifi", "wifi": wifi_selection,
                         "general": general_selection}
                client = mock.MagicMock()

                def frame(_client):
                    return (state["scene"], state[state["scene"]])

                def click(_client, button, count=1):
                    if button == "down":
                        scene = state["scene"]
                        state[scene] = (state[scene] + count) % (
                            7 if scene == "wifi" else 14)
                    elif button == "ok":
                        self.assertEqual(("wifi", 6), frame(client))
                        state["scene"] = "general"

                with (
                    mock.patch.object(wifi_audit, "_frame", side_effect=frame),
                    mock.patch.object(wifi_audit, "_click", side_effect=click),
                    mock.patch.object(wifi_audit, "_wait_change",
                                      side_effect=lambda client, *_args: frame(client)),
                    mock.patch.object(wifi_audit, "_title_crc", return_value=7),
                    mock.patch.object(wifi_audit, "_open_wifi") as open_wifi,
                ):
                    _title, selected = wifi_audit._select_boot_wifi_row(
                        client, wifi_selection, general_selection)
                self.assertEqual(("general", 13), selected)
                open_wifi.assert_not_called()

    def test_wifi_boot_toggle_recovers_after_reboot_failure(self):
        original, changed = b"original", b"changed"
        client = mock.MagicMock()
        reconnected = mock.MagicMock()
        recovered = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_check_saved_network_hint"),
            mock.patch.object(wifi_audit, "_select_boot_wifi_row",
                              side_effect=((7, original), (7, changed))),
            mock.patch.object(wifi_audit, "_wait_change",
                              side_effect=(changed, original)),
            mock.patch.object(wifi_audit, "_title_crc", return_value=123),
            mock.patch.object(wifi_audit, "_reboot_wifi",
                              side_effect=(TimeoutError("reboot failed"), recovered)),
            mock.patch.object(wifi_audit, "connect", return_value=reconnected),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            with self.assertRaisesRegex(TimeoutError, "reboot failed"):
                wifi_audit.run_boot_autoconnect_toggle(client)

        self.assertIn(mock.call(recovered, "ok"), click.call_args_list)
        recovered.close.assert_called_once_with()

    def test_wifi_boot_toggle_restores_after_interrupted_toggle_or_selection(self):
        original, changed = b"original", b"changed"
        for failure in ("toggle", "selection", "persistence"):
            with self.subTest(failure=failure):
                client = mock.MagicMock()
                rebooted = mock.MagicMock()
                recovery = mock.MagicMock()
                selections = [(7, original)]
                waits = []
                if failure == "toggle":
                    waits.append(TimeoutError("toggle interrupted"))
                else:
                    waits.append(changed)
                    selections.append(
                        AssertionError("selection failed") if failure == "selection"
                        else (7, original)
                    )
                selections.append((7, changed if failure != "persistence" else original))
                if failure != "persistence":
                    waits.append(original)
                with (
                    mock.patch.object(wifi_audit, "_check_saved_network_hint"),
                    mock.patch.object(wifi_audit, "_select_boot_wifi_row",
                                      side_effect=selections),
                    mock.patch.object(wifi_audit, "_wait_change", side_effect=waits),
                    mock.patch.object(wifi_audit, "_title_crc", return_value=123),
                    mock.patch.object(wifi_audit, "_reboot_wifi",
                                      side_effect=([recovery] if failure == "toggle"
                                                   else [rebooted, recovery])),
                    mock.patch.object(wifi_audit, "connect", return_value=mock.MagicMock()),
                    mock.patch.object(wifi_audit, "_click") as click,
                ):
                    with self.assertRaises((TimeoutError, AssertionError)):
                        wifi_audit.run_boot_autoconnect_toggle(client)
                self.assertEqual(
                    failure != "persistence",
                    mock.call(recovery, "ok") in click.call_args_list,
                )
                recovery.close.assert_called_once_with()

    def test_wifi_boot_cleanup_retries_after_reconnect_failure(self):
        original, changed = b"original", b"changed"
        recovered = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "connect",
                              side_effect=(TimeoutError("offline"), mock.MagicMock())),
            mock.patch.object(wifi_audit, "_reboot_wifi", return_value=recovered),
            mock.patch.object(wifi_audit, "_select_boot_wifi_row",
                              return_value=(7, changed)),
            mock.patch.object(wifi_audit, "_title_crc", return_value=123),
            mock.patch.object(wifi_audit, "_wait_change", return_value=original),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            wifi_audit._restore_boot_wifi("synthetic", 115200, original, changed)
        click.assert_called_once_with(recovered, "ok")
        recovered.close.assert_called_once_with()

    def test_wifi_boot_cleanup_does_not_toggle_unrecognized_state(self):
        with (
            mock.patch.object(wifi_audit, "connect", side_effect=lambda *_a, **_kw: mock.MagicMock()),
            mock.patch.object(wifi_audit, "_reboot_wifi", side_effect=lambda client: client),
            mock.patch.object(wifi_audit, "_select_boot_wifi_row", return_value=(7, b"unexpected")),
            mock.patch.object(wifi_audit, "_title_crc", return_value=123),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            with self.assertRaisesRegex(AssertionError, "could not restore"):
                wifi_audit._restore_boot_wifi("synthetic", 115200, b"original", b"changed")
        click.assert_not_called()

    def test_wifi_header_hint_detection_checks_right_header_region(self):
        framebuffer = bytearray(1024)
        self.assertFalse(wifi_audit._header_hint_visible(framebuffer))
        framebuffer[100 + (5 // 8) * 128] |= 1 << (5 % 8)
        self.assertTrue(wifi_audit._header_hint_visible(framebuffer))

    def test_wifi_boot_toggle_case_skips_cleanly_without_primary(self):
        general = b"general-row"
        picker = b"saved-networks-row"
        client = mock.MagicMock()
        title_crc = {general: 123, picker: 456}
        recovered = mock.MagicMock()

        with (
            mock.patch.object(wifi_audit, "_check_saved_network_hint"),
            mock.patch.object(wifi_audit, "_select_boot_wifi_row",
                              side_effect=((7, general), (7, general))),
            mock.patch.object(wifi_audit, "_wait_change", return_value=picker),
            mock.patch.object(wifi_audit, "_title_crc",
                              side_effect=lambda frame: title_crc[frame]),
            mock.patch.object(wifi_audit, "_wait_title",
                              side_effect=(AssertionError("picker remains open"),
                                           b"general", b"wifi")),
            mock.patch.object(wifi_audit, "_wait_main_menu", return_value=b"main") as wait_main,
            mock.patch.object(wifi_audit, "_click") as click,
            mock.patch.object(wifi_audit, "_reboot_wifi", return_value=recovered) as reboot,
            mock.patch.object(wifi_audit, "connect", return_value=mock.MagicMock()),
        ):
            with self.assertRaisesRegex(driver.HILSkip, "no primary saved network"):
                wifi_audit.run_boot_autoconnect_toggle(client)

        self.assertEqual(3, click.call_args_list.count(mock.call(client, "back")))
        reboot.assert_called_once()
        wait_main.assert_called_once_with(client, 5.0)
        self.assertNotIn(mock.call(recovered, "ok"), click.call_args_list)

    def test_explicit_hil_skip_does_not_trigger_recovery(self):
        case = hil.HilCase(
            "unit-skip",
            "Unit skip",
            lambda _client, _artifacts: (_ for _ in ()).throw(
                driver.HILSkip("safe prerequisite absent")
            ),
        )
        client = mock.MagicMock()
        connection = mock.MagicMock()
        connection.__enter__.return_value = client
        connection.__exit__.return_value = False

        with tempfile.TemporaryDirectory() as directory:
            with (
                mock.patch.object(hil, "connect", return_value=connection),
                mock.patch.object(hil, "_open_main_menu"),
                mock.patch.object(hil.m1_resume, "start"),
                mock.patch.object(hil.m1_resume, "finish"),
                mock.patch.object(hil.m1_ux_audit, "start"),
                mock.patch.object(hil.m1_ux_audit, "finish"),
                mock.patch.object(hil, "recover_device") as recover,
            ):
                result = hil.execute_case(case, "unused", 115200, pathlib.Path(directory))

        self.assertEqual("SKIP", result["status"])
        self.assertEqual("safe prerequisite absent", result["detail"])
        recover.assert_not_called()

    def test_bluetooth_audit_covers_the_static_scene_tree(self):
        self.assertEqual(22, len(bt_audit.TOP_LEVEL_TARGETS))
        labels = [label for label, _path, _edit in bt_audit.TOP_LEVEL_TARGETS]
        self.assertEqual(len(labels), len(set(labels)))
        for _label, path, _edit in bt_audit.TOP_LEVEL_TARGETS:
            self.assertIn(path[0], range(15))
        self.assertIn(("BLE Config/Edit", (3,), True), bt_audit.TOP_LEVEL_TARGETS)

    def test_rfid_and_nfc_audits_cover_the_static_scene_trees(self):
        self.assertEqual(41, len(rfid_audit.TOP_LEVEL_TARGETS))
        self.assertEqual(57, len(nfc_audit.TOP_LEVEL_TARGETS))
        for module, count in ((rfid_audit, 6), (nfc_audit, 7)):
            labels = [label for label, _path, _edit in module.TOP_LEVEL_TARGETS]
            self.assertEqual(len(labels), len(set(labels)))
            for _label, path, _edit in module.TOP_LEVEL_TARGETS:
                self.assertIn(path[0], range(count))
        self.assertIn(("iClass Keys", (6,), False), nfc_audit.TOP_LEVEL_TARGETS)

    @mock.patch("m1_rfid_menu_audit._click")
    @mock.patch("m1_rfid_menu_audit._wait_change")
    @mock.patch("m1_rfid_menu_audit._frame")
    def test_rfid_read_stability_covers_both_readers(self, frame, wait_change, _click):
        client = mock.MagicMock()
        menu, read, pet = (bytes(1024), bytes([1]) * 1024, bytes([2]) * 1024)
        frame.side_effect = [menu, read, read, pet, pet]
        wait_change.side_effect = [read, menu, read, menu, pet, menu, pet, menu]

        result = rfid_audit.run_read_stability(client, dwell_s=0.0)

        self.assertIn("Read and Pet Scanner", result)
        self.assertIn("requires live tags", result)
        self.assertEqual(2, client.info.call_count)
        client.close.assert_called_once_with()
        self.assertIn("rfid-read-stability", {case.test_id for case in hil.CASES})

    def test_raw_ask_capture_validator_checks_header_and_chunks(self):
        header = struct.pack("<IIffI", 0x4C464952, 1, 125000.0, 0.5, 600)
        self.assertTrue(rfid_audit.validate_raw_ask_capture(header))
        self.assertTrue(rfid_audit.validate_raw_ask_capture(
            header + (3).to_bytes(4, "little") + b"\x01\xac\x02"))
        self.assertFalse(rfid_audit.validate_raw_ask_capture(header[:19]))
        self.assertFalse(rfid_audit.validate_raw_ask_capture(
            header + (700).to_bytes(4, "little") + bytes(700)))
        self.assertFalse(rfid_audit.validate_raw_ask_capture(
            header + (3).to_bytes(4, "little") + b"\x01"))
        self.assertIn("rfid-raw-ask-capture", {case.test_id for case in hil.CASES})

    def test_raw_psk_capture_validator_checks_psk_header_and_chunks(self):
        header = struct.pack("<IIffI", 0x4C464952, 1, 62500.0, 0.25, 600)
        self.assertTrue(rfid_audit.validate_raw_psk_capture(header))
        self.assertTrue(rfid_audit.validate_raw_psk_capture(
            header + (3).to_bytes(4, "little") + b"\x01\xac\x02"))
        self.assertFalse(rfid_audit.validate_raw_ask_capture(header))
        self.assertFalse(rfid_audit.validate_raw_psk_capture(
            header + (3).to_bytes(4, "little") + b"\x01"))
        self.assertIn("rfid-raw-psk-capture", {case.test_id for case in hil.CASES})
        self.assertIn("rfid-raw-emulation", {case.test_id for case in hil.CASES})
        self.assertIn("rfid-write-password-cancel", {case.test_id for case in hil.CASES})

    def test_raw_emulation_fixture_exceeds_legacy_limit_with_valid_chunks(self):
        data = rfid_audit.raw_emulation_fixture()
        offset = 20
        pulses = 0
        while offset < len(data):
            size = int.from_bytes(data[offset:offset + 4], "little")
            offset += 4
            chunk = data[offset:offset + size]
            self.assertEqual(size, len(chunk))
            self.assertEqual(0, size % 2)
            for pair in range(0, size, 2):
                self.assertIn(chunk[pair], (0, 1))
                self.assertEqual(64, chunk[pair + 1])
                pulses += 1
            offset += size
        self.assertEqual(7201, pulses)
        self.assertEqual(20 + 7201 * 2 + 57 * 4, len(data))
        with self.assertRaises(ValueError):
            rfid_audit.raw_emulation_fixture(0)

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_read_stability_cancels_and_reenters_module(self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        menu, reading, main = bytes(1024), bytes([1]) * 1024, bytes([2]) * 1024
        frame.side_effect = [menu, reading, reading]
        wait_change.side_effect = [
            reading, menu, main, menu,
            reading, menu, main, menu,
        ]

        result = nfc_audit.run_read_cancel_stability(client, dwell_s=0.0)

        self.assertIn("without stale completion", result)
        self.assertEqual(8, click.call_count)
        reboot.assert_called_once_with(client, 2)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-read-stability", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_ndef_key_editor_enters_cancels_and_reenters(self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(9)]
        menu, extra, records, url, confirmation, key, _returned, _key2, _extra2 = frames
        frame.return_value = menu
        wait_change.side_effect = [
            extra, records, url, confirmation,
            key, confirmation, key, confirmation, extra,
        ]

        result = nfc_audit.run_ndef_key_editor(client)

        self.assertIn("without a tag write", result)
        self.assertGreaterEqual(click.call_args_list.count(mock.call(client, "left")), 2)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-ndef-key-editor", {case.test_id for case in hil.CASES})
        self.assertIn("nfc-ulc-key-store", {case.test_id for case in hil.CASES})
        self.assertIn("nfc-mfc-key-store", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_desfire_key_editor_enters_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        menu = bytes(1024)
        extra = bytes([1]) * 1024
        editor = bytes([2]) * 1024
        frame.return_value = menu
        wait_change.side_effect = [extra, editor, extra, editor, extra]

        result = nfc_audit.run_desfire_key_editor(client)

        self.assertIn("live authentication requires a compatible card", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 16)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-desfire-key-editor", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_desfire_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_desfire_read_cancel(client)
        self.assertIn("default-key Read DESFire", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 17)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-desfire-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_xiaomi_auth_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_xiaomi_auth_cancel(client)
        self.assertIn("Xiaomi authentication", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 18)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-xiaomi-auth-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_type4_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_type4_read_cancel(client)
        self.assertIn("Type 4 Tag read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 19)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-type4-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_emv_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_emv_read_cancel(client)
        self.assertIn("EMV read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 20)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-emv-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_ntag4xx_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_ntag4xx_read_cancel(client)
        self.assertIn("NTAG4xx read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 21)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-ntag4xx-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_felica_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_felica_read_cancel(client)
        self.assertIn("FeliCa read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 22)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-felica-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_st25tb_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_st25tb_read_cancel(client)
        self.assertIn("ST25TB read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 23)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-st25tb-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_slix_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_slix_read_cancel(client)
        self.assertIn("SLIX read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 24)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-slix-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mfc_plus_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_mfc_plus_read_cancel(client)
        self.assertIn("MIFARE Plus read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 25)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-mfc-plus-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_nfcv_read_cancels_and_reenters(
            self, frame, wait_change, click, reboot):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        frame.return_value = bytes(1024)
        extra = bytes([1]) * 1024
        reading = bytes([2]) * 1024
        wait_change.side_effect = [extra, reading, extra, reading, extra]
        result = nfc_audit.run_nfcv_read_cancel(client)
        self.assertIn("ISO15693-3 read", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        click.assert_any_call(client, "down", 26)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-nfcv-read-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_iso14443_base_reads_cancel_and_reenter(
            self, frame, wait_change, click, reboot):
        cases = (
            (nfc_audit.run_3a_read_cancel, 27, "ISO14443-3A read", "nfc-3a-read-cancel"),
            (nfc_audit.run_3b_read_cancel, 28, "ISO14443-3B read", "nfc-3b-read-cancel"),
            (nfc_audit.run_4a_read_cancel, 29, "ISO14443-4A read", "nfc-4a-read-cancel"),
            (nfc_audit.run_4b_read_cancel, 30, "ISO14443-4B read", "nfc-4b-read-cancel"),
        )
        registered = {case.test_id for case in hil.CASES}
        for runner, selection, label, test_id in cases:
            with self.subTest(protocol=label):
                client = mock.MagicMock()
                reboot.side_effect = lambda client, _selection: client
                frame.return_value = bytes(1024)
                wait_change.side_effect = [bytes([1]) * 1024, bytes([2]) * 1024,
                                           bytes([1]) * 1024, bytes([2]) * 1024,
                                           bytes([1]) * 1024]
                result = runner(client)
                self.assertIn(label, result)
                click.assert_any_call(client, "down", selection)
                client.info.assert_called_once_with()
                client.close.assert_called_once_with()
                self.assertIn(test_id, registered)

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mfc_restore_cancel_cleans_fixture_without_write(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, card_actions, confirmation, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, card_actions, confirmation, returned]

        result = nfc_audit.run_mfc_restore_cancel(client)

        path = "0:/NFC/hapax_mfc_restore_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Classic 1K", fixture)
        self.assertIn(b"Block 1:", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("without a card write", result)
        self.assertIn("nfc-mfc-restore-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_st25tb_restore_cancel_cleans_fixture_without_write(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, card_actions, confirmation, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, card_actions, confirmation, returned]

        result = nfc_audit.run_st25tb_restore_cancel(client)

        path = "0:/NFC/hapax_st25tb_restore_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"ST25TB Type: 512AT", fixture)
        self.assertIn(b"Block 0:", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("without a card write", result)
        self.assertIn("nfc-st25tb-restore-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_nfcv_restore_cancel_cleans_fixture_without_write(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, card_actions, confirmation, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, card_actions, confirmation, returned]

        result = nfc_audit.run_nfcv_restore_cancel(client)

        path = "0:/NFC/hapax_nfcv_restore_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: SLIX2", fixture)
        self.assertIn(b"UID: E0 04 01 08 04 03 02 01", fixture)
        self.assertIn(b"Password Write: 00 00 00 00", fixture)
        self.assertIn(b"Protection Condition: 02", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("without a tag write", result)
        self.assertIn("nfc-nfcv-restore-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_felica_restore_cancel_cleans_fixture_without_write(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, card_actions, confirmation, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, card_actions, confirmation, returned]

        result = nfc_audit.run_felica_restore_cancel(client)

        path = "0:/NFC/hapax_felica_restore_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Felica", fixture)
        self.assertIn(b"Service codes: 00 0B", fixture)
        self.assertIn(b"Block 0:", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("without a card write", result)
        self.assertIn("nfc-felica-restore-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_felica_emulation_starts_and_cancels_with_cleanup(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, emulation, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, emulation, returned]

        result = nfc_audit.run_felica_emulate_cancel(client)

        path = "0:/NFC/hapax_felica_emulate_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Felica", fixture)
        self.assertIn(b"PMM: 10 11 12 13 14 15 16 17", fixture)
        self.assertIn(b"System codes: 00 01", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("SENSF", result)
        self.assertIn("nfc-felica-emulate-cancel", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_t4t_ndef_info_loads_repeated_lines_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, summary, info = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_t4t_ndef_info(client)

        path = "0:/NFC/hapax_t4t_ndef_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"NDEF Data Size: 20", fixture)
        self.assertEqual(2, fixture.count(b"NDEF Data:"))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("repeated lines loaded", result)
        self.assertIn("nfc-t4t-ndef-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_nfcb_info_loads_momentum_metadata_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, summary, info = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_nfcb_info(client)

        path = "0:/NFC/hapax_nfcb_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: ISO14443-4B", fixture)
        self.assertIn(b"Application data: 00 11 22 01", fixture)
        self.assertIn(b"Protocol info: 00 81 80", fixture)
        self.assertIn(b"NDEF Data Size: 4", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Momentum ISO14443-4B", result)
        self.assertIn("nfc-nfcb-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_emv_info_loads_momentum_fields_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, transactions = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, transactions, transactions]

        result = nfc_audit.run_emv_info(client)

        path = "0:/NFC/hapax_emv_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: EMV", fixture)
        self.assertIn(b"PAN length: 8", fixture)
        self.assertIn(b"AID: A0 00 00 04", fixture)
        self.assertIn(b"Application interchange profile: 18 00", fixture)
        self.assertIn(b"PIN try counter: 3", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Momentum EMV", result)
        self.assertIn("nfc-emv-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_trt_info_parses_ticket_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, summary, info = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_trt_info(client)

        path = "0:/NFC/hapax_trt_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Ultralight", fixture)
        self.assertIn(b"Page 12: 02", fixture)
        self.assertEqual(15, fixture.count(b"\r\nPage "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("TRT", result)
        self.assertIn("nfc-trt-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mykey_info_navigates_history_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(8)]
        menu, browser, actions, summary, info, activity, history, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, activity, history, returned]

        result = nfc_audit.run_mykey_info(client)

        path = "0:/NFC/hapax_mykey_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: ST25TB", fixture)
        self.assertIn(b"ST25TB Type: X4K", fixture)
        self.assertIn(b"System OTP Block: FE FF FF FF", fixture)
        self.assertIn(b"Block 8: 31 12 26 00", fixture)
        self.assertIn(b"Block 53: FE 19 04 D2", fixture)
        self.assertEqual(128, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("MyKey", result)
        self.assertIn("nfc-mykey-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_csc_info_parses_card_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_csc_info(client)

        path = "0:/NFC/hapax_csc_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Classic 1K", fixture)
        self.assertIn(b"Block 4: D2 04 02 00", fixture)
        self.assertIn(b"Block 8: D2 04 02 00", fixture)
        self.assertIn(b"Block 13: 01", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("CSC", result)
        self.assertIn("nfc-csc-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_hworld_info_parses_vip_card_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_hworld_info(client)

        path = "0:/NFC/hapax_hworld_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Classic 1K", fixture)
        self.assertIn(b"Block 5: 00 00 1A 0C 1F 17 3B 1B 01 02 06 1E 00 08 05 00", fixture)
        self.assertIn(b"54 30 71 54 30 71 00 00 00 00 5F 01 01 5F 01 01", fixture)
        self.assertIn(b"20 05 10 24 12 34", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("H World", result)
        self.assertIn("nfc-hworld-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_metromoney_info_parses_balance_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_metromoney_info(client)

        path = "0:/NFC/hapax_metromoney_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Classic 1K", fixture)
        self.assertIn(b"Block 5: 39 05 00 00", fixture)
        self.assertIn(b"9C 61 65 85 E2 6D", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Metromoney", result)
        self.assertIn("nfc-metromoney-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_washcity_info_parses_balance_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_washcity_info(client)

        path = "0:/NFC/hapax_washcity_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"UID: 04 01 02 03 04 05 06", fixture)
        self.assertIn(b"Block 4: 00 00 04 D2", fixture)
        self.assertIn(b"C7 8A 3D 0E 1B CD", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("WashCity", result)
        self.assertIn("nfc-washcity-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_microel_info_parses_credit_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_microel_info(client)

        path = "0:/NFC/hapax_microel_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"UID: 01 02 03 04", fixture)
        self.assertIn(b"Block 4: 00 00 00 00 00 D2 04", fixture)
        self.assertIn(b"Block 5: 00 00 00 00 00 E8 03", fixture)
        self.assertIn(b"0B 98 AD 7F 21 F3", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Microel", result)
        self.assertIn("nfc-microel-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mizip_info_parses_credit_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_mizip_info(client)

        path = "0:/NFC/hapax_mizip_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"UID: 01 02 03 04", fixture)
        self.assertIn(b"Block 8: 00 D2 04", fixture)
        self.assertIn(b"Block 9: 00 E8 03", fixture)
        self.assertIn(b"Block 10: 55", fixture)
        self.assertIn(b"B4 C1 32 43 9E EF", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("MiZIP", result)
        self.assertIn("nfc-mizip-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_hi_info_parses_uid_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_hi_info(client)

        path = "0:/NFC/hapax_hi_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"UID: 04 01 02 03 04 05 06", fixture)
        self.assertIn(b"30 87 1C F6 0C F1", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("HI", result)
        self.assertIn("nfc-hi-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_hid_info_parses_credential_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        with mock.patch("zlib.crc32", return_value=0xAC0ED00E):
            result = nfc_audit.run_hid_info(client)

        path = "0:/NFC/hapax_hid_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"48 49 44 20 49 53", fixture)
        self.assertIn(b"Block 5: 00 00 00 00 00 00 00 00 00 00 00 00 04 12 34 56", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("HID", result)
        self.assertIn("nfc-hid-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_aime_info_parses_access_code_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_aime_info(client)

        path = "0:/NFC/hapax_aime_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Block 1: 53 42 53 44", fixture)
        self.assertIn(b"Block 2: 00 00 00 00 00 00 30 12 34 56 78 90 12 34 56 78", fixture)
        self.assertIn(b"DE AD 01", fixture)
        self.assertIn(b"57 43 43 46 76 32", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Aime", result)
        self.assertIn("nfc-aime-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_two_cities_info_parses_4k_card_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_two_cities_info(client)

        path = "0:/NFC/hapax_two_cities_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Classic 4K", fixture)
        self.assertIn(b"Block 16: 38 18 00 00", fixture)
        self.assertIn(b"Block 32: 00 00 12 34 56 70", fixture)
        self.assertIn(b"E5 6A C1 27 DD 45", fixture)
        self.assertEqual(256, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Two Cities", result)
        self.assertIn("nfc-two-cities-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_banapass_info_navigates_pages_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(7)]
        menu, browser, actions, summary, info, details, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, details, returned]

        result = nfc_audit.run_banapass_info(client)

        path = "0:/NFC/hapax_banapass_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Block 1: 00 00 4E 42 47 49 43 21 01 02 03 04 05 06 07 08", fixture)
        self.assertIn(b"30 12 34 56 78 90 12 34 56 78", fixture)
        self.assertIn(b"60 90 D0 06 32 F5", fixture)
        self.assertIn(b"57 43 43 46 76 32", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Banapass", result)
        self.assertIn("nfc-banapass-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_umarsh_info_navigates_pages_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(7)]
        menu, browser, actions, summary, info, dates, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, dates, returned]

        result = nfc_audit.run_umarsh_info(client)

        path = "0:/NFC/hapax_umarsh_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Block 32: 12 34 56 78 ED CB A9 87", fixture)
        self.assertIn(b"A0 34 56 78 0A", fixture)
        self.assertIn(b"Block 34: 36 22 00 01 02 03", fixture)
        self.assertEqual(64, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Umarsh", result)
        self.assertIn("nfc-umarsh-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_myki_info_loads_desfire_file_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_myki_info(client)

        path = "0:/NFC/hapax_myki_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"DESFire applications: 00 11 F2", fixture)
        self.assertIn(b"App 00 files: 0F", fixture)
        self.assertIn(b"App 00 file 0F data: C9 B4 04 00 81 96 98 00", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Myki", result)
        self.assertIn("nfc-myki-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_itso_info_loads_desfire_file_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_itso_info(client)

        path = "0:/NFC/hapax_itso_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"DESFire applications: 16 02 A0", fixture)
        self.assertIn(b"App 00 file 0F data size: 32", fixture)
        self.assertIn(b"00 00 00 12 34 63 35 97 81 23 45 67 89 01 CD EF", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("ITSO", result)
        self.assertIn("nfc-itso-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_opal_info_loads_desfire_file_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(7)]
        menu, browser, actions, summary, info, journey, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, journey, returned]

        with mock.patch("zlib.crc32", return_value=0xCB30FBAA):
            result = nfc_audit.run_opal_info(client)

        path = "0:/NFC/hapax_opal_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"DESFire applications: 31 45 53", fixture)
        self.assertIn(b"App 00 file 07 data size: 16", fixture)
        self.assertIn(b"15 CD 5B 07", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Opal", result)
        self.assertIn("nfc-opal-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_all_in_one_info_loads_card_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(6)]
        menu, browser, actions, summary, info, returned = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, returned]

        result = nfc_audit.run_all_in_one_info(client)

        path = "0:/NFC/hapax_all_in_one_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Page 4: 45 D9 02 34", fixture)
        self.assertIn(b"Page 5: 12 34 1A", fixture)
        self.assertIn(b"Page 8: 03", fixture)
        self.assertEqual(10, fixture.count(b"\r\nPage "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("All-In-One", result)
        self.assertIn("nfc-all-in-one-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mfc_plus_ev_info_loads_version_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, summary, info = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_mfc_plus_ev_info(client)

        path = "0:/NFC/hapax_mfc_plus_ev_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Card Type: Mifare Plus EV1", fixture)
        self.assertIn(b"Security Level: SL3", fixture)
        self.assertIn(b"PICC Version:", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("live reads require a compatible card", result)
        self.assertIn("nfc-mfc-plus-ev-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mfc_plus_ats_info_loads_sl1_blocks_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(5)]
        menu, browser, actions, summary, info = frames
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_mfc_plus_ats_info(client)

        path = "0:/NFC/hapax_mfc_plus_ats_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Security Level: SL1", fixture)
        self.assertIn(b"ATS: 0C 70", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("live reads require a compatible card", result)
        self.assertIn("nfc-mfc-plus-ats-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_mfc_plus_info_loads_sl2_blocks_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        menu = bytes(1024)
        browser = bytes([1]) * 1024
        actions = bytes([2]) * 1024
        summary = bytes([3]) * 1024
        info = bytes([4]) * 1024
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_mfc_plus_info(client)

        path = "0:/NFC/hapax_mfc_plus_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: Mifare Plus", fixture)
        self.assertIn(b"Security Level: SL2", fixture)
        self.assertIn(b"Block 0:", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("live reads require a compatible card", result)
        self.assertIn("nfc-mfc-plus-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_ntag4xx_info_loads_synthetic_version_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        menu = bytes(1024)
        browser = bytes([1]) * 1024
        actions = bytes([2]) * 1024
        summary = bytes([3]) * 1024
        info = bytes([4]) * 1024
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_ntag4xx_info(client)

        path = "0:/NFC/hapax_ntag4xx_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: NTAG4xx", fixture)
        picc_line = next(line for line in fixture.splitlines() if line.startswith(b"PICC Version:"))
        self.assertEqual(29, len(picc_line.split()) - 2)
        self.assertTrue(picc_line.endswith(b" 15"))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("29-byte", result)
        self.assertIn("live detection requires a compatible card", result)
        self.assertIn("nfc-ntag4xx-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_st25tb_info_loads_typed_blocks_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        menu = bytes(1024)
        browser = bytes([1]) * 1024
        actions = bytes([2]) * 1024
        summary = bytes([3]) * 1024
        info = bytes([4]) * 1024
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_st25tb_info(client)

        path = "0:/NFC/hapax_st25tb_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"ST25TB Type: X4K", fixture)
        self.assertIn(b"System OTP Block: DE AD BE EF", fixture)
        self.assertIn(b"Block 0: 00 01 02 03", fixture)
        self.assertIn(b"Block 127: 7F 80 81 82", fixture)
        self.assertEqual(128, fixture.count(b"\r\nBlock "))
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("128 blocks", result)
        self.assertIn("live reads require a compatible card", result)
        self.assertIn("nfc-st25tb-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_slix_info_loads_momentum_order_uid_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        menu = bytes(1024)
        browser = bytes([1]) * 1024
        actions = bytes([2]) * 1024
        summary = bytes([3]) * 1024
        info = bytes([4]) * 1024
        frame.return_value = menu
        wait_change.side_effect = [browser, actions, summary, info, summary]

        result = nfc_audit.run_slix_info(client)

        path = "0:/NFC/hapax_slix_info_test.nfc"
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"Device type: SLIX2", fixture)
        self.assertIn(b"UID: E0 04 01 08 04 03 02 01", fixture)
        self.assertIn(b"Capabilities: Default", fixture)
        self.assertIn(b"Password Read: 00 00 00 00", fixture)
        self.assertIn(b"Password Write: 00 00 00 00", fixture)
        self.assertIn(b"Password Privacy: 0F 0F 0F 0F", fixture)
        self.assertIn(b"Password Destroy: 0F 0F 0F 0F", fixture)
        self.assertIn(b"Password EAS: 00 00 00 00", fixture)
        self.assertIn(b"Privacy Mode: true", fixture)
        signature_line = next(line for line in fixture.splitlines() if line.startswith(b"Signature:"))
        self.assertEqual(32, len(signature_line.split()) - 1)
        self.assertTrue(signature_line.endswith(b" 1F"))
        self.assertIn(b"Protection Pointer: 10", fixture)
        self.assertIn(b"Protection Condition: 20", fixture)
        self.assertIn(b"Lock EAS: true", fixture)
        self.assertIn(b"Lock PPL: false", fixture)
        self.assertIn(b"Block Count: 2", fixture)
        self.assertIn(b"Block Size: 4", fixture)
        self.assertIn(b"Security Status: 00 01", fixture)
        self.assertIn(b"DSFID: 12", fixture)
        self.assertIn(b"AFI: 34", fixture)
        self.assertIn(b"IC Reference: 56", fixture)
        client.delete_file.assert_called_once_with(path)
        client.close.assert_called_once_with()
        self.assertIn("Momentum-order SLIX2", result)
        self.assertIn("signature", result)
        self.assertIn("privacy", result)
        self.assertIn("protection/lock", result)
        self.assertIn("block-security data", result)
        self.assertIn("live detection requires a compatible card", result)
        self.assertIn("nfc-slix-info", {case.test_id for case in hil.CASES})

    @mock.patch("m1_nfc_menu_audit.select_named_file", return_value=True)
    @mock.patch("m1_nfc_menu_audit._reboot_menu")
    @mock.patch("m1_nfc_menu_audit._click")
    @mock.patch("m1_nfc_menu_audit._wait_change")
    @mock.patch("m1_nfc_menu_audit._frame")
    def test_nfc_desfire_info_cycles_pages_and_cleans_fixture(
            self, frame, wait_change, click, reboot, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = []
        reboot.side_effect = lambda client, _selection: client
        frames = [bytes([value]) * 1024 for value in range(12)]
        (menu, browser, actions, summary, metadata, security, files, second_app,
         app_keys, second_keys, data_page, second_data) = frames
        frame.return_value = menu
        wait_change.side_effect = [
            browser, actions, summary, metadata, security, files,
            second_app, files, app_keys, second_keys, app_keys, data_page,
            second_data, data_page, metadata, actions,
        ]

        result = nfc_audit.run_desfire_info(client)

        path = "0:/NFC/hapax_desfire_info_test.nfc"
        self.assertIn("metadata/security/files/app-keys/data", result)
        select_named.assert_called_once_with(
            client, "0:/NFC", "hapax_desfire_info_test.nfc")
        written = client.write_file.call_args.args
        self.assertEqual(path, written[0])
        self.assertIn(b"App 00 files: 00 01", written[1])
        self.assertIn(b"App 00 key 01 version: 21", written[1])
        self.assertIn(b"DESFire key 01 version: 11", written[1])
        self.assertIn(b"App 01 file 02 settings", written[1])
        self.assertIn(b"App 00 file 00 data:", written[1])
        self.assertIn(b"App 00 file 01 data: 2A 00 00 00", written[1])
        self.assertIn(b"App 01 file 02 data: A0 A1", written[1])
        self.assertIn(b"App 01 file 03 settings: 05 20", written[1])
        self.assertIn(b"App 00 file 00 settings: 00 80", written[1])
        self.assertIn(b"App 00 file 00 data size: 64", written[1])
        self.assertIn(b"App 01 file 02 data size: 64", written[1])
        self.assertEqual(2, written[1].count(b"App 00 file 00 data:"))
        self.assertEqual(2, written[1].count(b"App 01 file 02 data:"))
        client.delete_file.assert_called_once_with(path)
        client.info.assert_called_once_with()
        client.close.assert_called_once_with()
        self.assertIn("nfc-desfire-info", {case.test_id for case in hil.CASES})
        self.assertGreaterEqual(click.call_args_list.count(mock.call(client, "right")), 4)

    def test_settings_audit_covers_safe_destinations(self):
        self.assertEqual(28, len(settings_audit.TOP_LEVEL_TARGETS))
        self.assertEqual(7, len(settings_audit.SKIPPED_DESTRUCTIVE))
        labels = [label for label, _path, _edit in settings_audit.TOP_LEVEL_TARGETS]
        self.assertEqual(len(labels), len(set(labels)))
        for _label, path, _edit in settings_audit.TOP_LEVEL_TARGETS:
            self.assertIn(path[0], range(7))
        self.assertIn(("LCD/Secondary Color", (1, 4), False),
                      settings_audit.TOP_LEVEL_TARGETS)
        self.assertIn(("LCD/Text Scroll", (1, 13), False),
                      settings_audit.TOP_LEVEL_TARGETS)

    def test_misc_audit_covers_remaining_non_subghz_menus(self):
        self.assertEqual(21, len(misc_audit.IR_TARGETS))
        self.assertEqual(5, len(misc_audit.GPIO_TARGETS))
        self.assertEqual(0, len(misc_audit.GAMES_TARGETS))
        self.assertEqual(4, len(misc_audit.IR_SAVED_ACTIONS))
        self.assertEqual(3, len(misc_audit.CUSTOM_REMOTE_ACTIONS))
        self.assertEqual(3, len(misc_audit.CUSTOM_BUTTON_ACTIONS))
        for module, count in ((misc_audit.IR_TARGETS, 6),
                              (misc_audit.GPIO_TARGETS, 6),
                              (misc_audit.GAMES_TARGETS, 0)):
            labels = [label for label, _path, _repeat in module]
            self.assertEqual(len(labels), len(set(labels)))
            for _label, path, _repeat in module:
                self.assertIn(path[0], range(count))

    def test_misc_uart_bridge_reconnects_after_exit_and_reentry(self):
        client = mock.MagicMock()
        client.port.port = "TEST"
        client.port.baudrate = 115200
        reconnected = mock.MagicMock()
        reconnected.port.port = "TEST"
        reconnected.port.baudrate = 115200
        final = mock.MagicMock()
        with (
            mock.patch.object(misc_audit, "connect", side_effect=(reconnected, final)) as reconnect,
            mock.patch.object(misc_audit, "_frame", return_value=b"menu"),
            mock.patch.object(misc_audit, "_title_crc", return_value=1234),
            mock.patch.object(misc_audit, "_wait_change", return_value=b"bridge"),
            mock.patch.object(misc_audit, "_wait_title", return_value=b"menu") as wait_title,
            mock.patch.object(misc_audit, "_click") as click,
            mock.patch.object(misc_audit.m1_ux_audit, "observe") as observe,
        ):
            result = misc_audit._audit_uart_bridge(client)

        self.assertIs(final, result)
        self.assertEqual(2, reconnect.call_count)
        reconnect.assert_has_calls((
            mock.call("TEST", 115200, timeout=20),
            mock.call("TEST", 115200, timeout=20),
        ))
        self.assertEqual([
            mock.call(client, "down", 3), mock.call(client, "ok"),
            mock.call(client, "back"), mock.call(reconnected, "ok"),
            mock.call(reconnected, "back"),
        ], click.call_args_list)
        self.assertEqual(2, wait_title.call_count)
        self.assertEqual(2, observe.call_count)
        client.close.assert_called_once_with()
        reconnected.close.assert_called_once_with()

    def test_subghz_audit_covers_safe_destinations(self):
        self.assertEqual(30, len(subghz_audit.TOP_LEVEL_TARGETS))
        self.assertIn(("Analyzer/Proto Pirate Receiver/Config", (4, 5, 0), True),
                      subghz_audit.TOP_LEVEL_TARGETS)
        self.assertEqual(20, len(subghz_audit.ADD_MANUALLY_TARGETS))
        self.assertEqual(3, len(subghz_audit.KEELOQ_EDITOR_CHAIN))
        self.assertEqual(4, len(subghz_audit.SAVED_ACTIONS))
        self.assertEqual(3, len(subghz_audit.MORE_RAW_ACTIONS))
        for _label, path, _config in subghz_audit.TOP_LEVEL_TARGETS:
            self.assertIn(path[0], range(13))
        self.assertEqual((
            ("Restaurant Pager/Config", 6),
            ("TPMS/Config", 7),
            ("Weather Station/Config", 8),
        ), subghz_audit.RECEIVER_CONFIG_TARGETS)

    def test_subghz_receiver_configs_are_run_and_checkpointed(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "TOP_LEVEL_TARGETS", ()),
            mock.patch.object(subghz_audit, "add_manually_targets", return_value=()),
            mock.patch.object(subghz_audit, "KEELOQ_EDITOR_CHAIN", ()),
            mock.patch.object(subghz_audit, "resume_targets", side_effect=lambda targets: targets),
            mock.patch.object(subghz_audit, "should_run", return_value=False),
            mock.patch.object(subghz_audit, "_audit_receiver_config",
                              return_value=client) as audit,
            mock.patch.object(subghz_audit, "_run_keeloq_editor_chain", return_value=client),
            mock.patch.object(subghz_audit, "_run_saved_actions",
                              return_value=(client, ["Saved actions", "MoreRAW actions"])),
            mock.patch.object(subghz_audit, "log_pass") as log_pass,
        ):
            subghz_audit.run(client)
        self.assertEqual([mock.call(client, index) for index in (6, 7, 8)],
                         audit.call_args_list)
        self.assertEqual([mock.call(label) for label, _ in
                          subghz_audit.RECEIVER_CONFIG_TARGETS], log_pass.call_args_list)

    def test_subghz_receiver_config_cycles_and_reenters(self):
        client = mock.MagicMock()
        for selection in (6, 7, 8):
            with self.subTest(selection=selection):
                frames = iter((b"read", b"config", b"receiver", b"selected",
                               b"changed", b"selected", b"receiver",
                               b"receiver", b"receiver"))
                with (
                    mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
                    mock.patch.object(subghz_audit, "_frame", return_value=b"menu"),
                    mock.patch.object(subghz_audit, "_title_crc", side_effect=lambda f: f),
                    mock.patch.object(subghz_audit, "_wait_change",
                                      side_effect=lambda *_args: next(frames)),
                    mock.patch.object(subghz_audit, "_wait_title",
                                      side_effect=lambda _c, title, _t: title),
                    mock.patch.object(subghz_audit, "_click") as click,
                    mock.patch.object(subghz_audit.m1_ux_audit, "observe"),
                ):
                    self.assertIs(client, subghz_audit._audit_receiver_config(client, selection))
                expected_clicks = [
                    mock.call(client, "ok"), mock.call(client, "left"),
                    mock.call(client, "down", selection), mock.call(client, "ok"),
                    mock.call(client, "left"), mock.call(client, "up", 10),
                ]
                if selection != 8:
                    expected_clicks.extend((
                        mock.call(client, "right"), mock.call(client, "left"),
                    ))
                expected_clicks.extend((
                    mock.call(client, "back"), mock.call(client, "back"),
                    mock.call(client, "ok"), mock.call(client, "left"),
                    mock.call(client, "back"), mock.call(client, "back"),
                ))
                self.assertEqual(expected_clicks, click.call_args_list)

    def test_misc_audit_never_selects_badusb_scripts_or_external_apps(self):
        client = mock.MagicMock()
        current_menu = []
        audited_menus = []

        def reopen(current, selection):
            current_menu.append(selection)
            return current

        def audit(_client, _path, _edit, _wait):
            audited_menus.append(current_menu[-1])

        with (
            mock.patch.object(misc_audit, "_reboot_menu", side_effect=reopen),
            mock.patch.object(misc_audit, "_reboot_main",
                              side_effect=lambda current: reopen(current, 9)),
            mock.patch.object(misc_audit, "_open_apps_menu", return_value=False),
            mock.patch.object(misc_audit, "_audit_path", side_effect=audit),
            mock.patch.object(misc_audit, "_audit_power_toggle"),
            mock.patch.object(misc_audit, "_audit_uart_bridge",
                              side_effect=lambda current: current),
            mock.patch.object(misc_audit, "_wait_title", return_value=b"frame"),
            mock.patch.object(misc_audit, "_run_ir_saved_actions",
                              side_effect=lambda current: (current, 0, [])),
            mock.patch.object(misc_audit, "_run_custom_actions",
                              side_effect=lambda current: (current, 0, [])),
            mock.patch.object(misc_audit, "_audit_slot_action_animation",
                              side_effect=lambda current: current),
            mock.patch.object(misc_audit, "_frame", return_value=b"frame"),
            mock.patch.object(misc_audit, "_title_crc", return_value=0xB103D59A),
        ):
            misc_audit.run(client)
        self.assertTrue(all(selection not in (7, 9) for selection in audited_menus))

    def test_slot_action_animation_audit_restores_original_text_size(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(misc_audit, "_reboot_settings", return_value=client),
            mock.patch.object(misc_audit, "_open_lcd_row", return_value=b"original"),
            mock.patch.object(misc_audit, "_selected_row_crc", return_value=123),
            mock.patch.object(misc_audit, "_set_text_size", return_value=client) as set_size,
            mock.patch.object(misc_audit, "_reboot_menu", return_value=client),
            mock.patch.object(misc_audit, "_frame", return_value=b"initial"),
            mock.patch.object(misc_audit, "_wait_change", return_value=b"animated"),
            mock.patch.object(misc_audit.m1_ux_audit, "observe") as observe,
            mock.patch.object(misc_audit, "_click"),
        ):
            result = misc_audit._audit_slot_action_animation(client)
        self.assertIs(client, result)
        self.assertEqual([
            mock.call(client, misc_audit.MEDIUM_TEXT_SIZE_ROW_CRC),
            mock.call(client, 123),
        ], set_size.call_args_list)
        self.assertEqual(2, observe.call_count)

    def test_slot_action_animation_rejects_static_frame_and_restores(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(misc_audit, "_reboot_settings", return_value=client),
            mock.patch.object(misc_audit, "_open_lcd_row", return_value=b"original"),
            mock.patch.object(misc_audit, "_selected_row_crc", return_value=123),
            mock.patch.object(misc_audit, "_set_text_size", return_value=client) as set_size,
            mock.patch.object(misc_audit, "_reboot_menu", return_value=client),
            mock.patch.object(misc_audit, "_frame", return_value=b"static"),
            mock.patch.object(misc_audit, "_wait_change", return_value=b"static"),
            mock.patch.object(misc_audit, "_click"),
        ):
            with self.assertRaisesRegex(AssertionError, "did not animate"):
                misc_audit._audit_slot_action_animation(client)
        self.assertEqual(mock.call(client, 123), set_size.call_args_list[-1])

    def test_custom_remote_detection_ignores_keyboard_animation(self):
        client = mock.MagicMock()
        title_crcs = {
            b"keyboard-old": 1234,
            b"keyboard-animated": 1234,
            b"custom-buttons": 5678,
        }
        with (
            mock.patch.object(misc_audit, "_open_custom_root", return_value=client),
            mock.patch.object(misc_audit, "_custom_new_remote_vkb",
                              return_value=b"keyboard-old"),
            mock.patch.object(misc_audit, "_frame", return_value=b"root"),
            mock.patch.object(misc_audit, "_wait_change",
                              return_value=b"keyboard-animated"),
            mock.patch.object(misc_audit, "_title_crc",
                              side_effect=lambda frame: title_crcs[frame]),
            mock.patch.object(misc_audit, "_click"),
        ):
            _client, present = misc_audit._open_custom_remote(client)
        self.assertFalse(present)

    def test_delete_audits_never_confirm_after_opening_dialog(self):
        unsafe = ('_frame(client) _click(client, "down") '
                  '_click(client, "ok") _frame(client)')
        for module in (misc_audit, rfid_audit, nfc_audit, subghz_audit):
            source = pathlib.Path(module.__file__).read_text(encoding="utf-8")
            normalized = " ".join(source.split())
            self.assertNotIn(unsafe, normalized, module.__file__)


class TestAuditSafety(unittest.TestCase):
    def test_navigation_rejects_unchanged_destination(self):
        for module in (bt_audit, wifi_audit):
            with (
                mock.patch.object(module, "_frame", return_value=b"same"),
                mock.patch.object(module, "_wait_change", return_value=b"same"),
                mock.patch.object(module, "_title_crc", return_value=1),
                mock.patch.object(module, "_click"),
            ):
                with self.assertRaisesRegex(AssertionError, "did not change"):
                    module._audit_path(mock.MagicMock(), (0,), False, 0.1) \
                        if module is bt_audit else module._audit_path(
                            mock.MagicMock(), (0,), 0.1)

    def test_parent_title_wait_allows_async_redraw(self):
        with (
            mock.patch.object(wifi_audit, "_frame", side_effect=(b"stale", b"parent")),
            mock.patch.object(wifi_audit, "_title_crc",
                              side_effect=lambda frame: {b"stale": 1, b"parent": 2}[frame]),
            mock.patch.object(wifi_audit.time, "monotonic", side_effect=(0.0, 0.0)),
            mock.patch.object(wifi_audit.time, "sleep"),
        ):
            self.assertEqual(b"parent", wifi_audit._wait_title(mock.MagicMock(), 2, 1.0))

    def test_apps_absence_never_launches_settings_as_an_app(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(bt_audit, "_click") as click,
            mock.patch.object(bt_audit, "_frame", return_value=b"frame"),
            mock.patch.object(bt_audit, "_title_crc", return_value=0xB103D59A),
            mock.patch.object(bt_audit, "_wait_change", return_value=b"frame"),
        ):
            self.assertFalse(bt_audit._open_apps_menu(client))
        click.assert_called_once_with(client, "down", 9)

    def test_settings_skips_conditional_apps_entry(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(bt_audit, "_click") as click,
            mock.patch.object(bt_audit, "_frame", return_value=b"frame"),
            mock.patch.object(bt_audit, "_title_crc",
                              side_effect=(1234, 0xB103D59A, 0xB103D59A)),
            mock.patch.object(bt_audit, "_wait_change",
                              side_effect=(b"frame", b"settings-open")),
        ):
            bt_audit._open_settings_menu(client)
        self.assertEqual(
            [mock.call(client, "down", 10), mock.call(client, "ok")],
            click.call_args_list,
        )

    def test_file_icon_detection_supports_all_text_sizes(self):
        for row, row_height in ((0, 8), (2, 10), (3, 13)):
            framebuffer = bytearray(1024)
            for dy, value in enumerate(saved_audit._FILE_ICON):
                for dx in range(10):
                    if (value >> dx) & 1:
                        y = 12 + row * row_height + dy
                        framebuffer[1 + dx + (y // 8) * 128] |= 1 << (y % 8)
            self.assertTrue(saved_audit._is_file_icon(framebuffer, row, row_height))

    def test_file_icon_must_be_on_selected_row(self):
        framebuffer = bytearray(1024)
        for dy, value in enumerate(saved_audit._FILE_ICON):
            for dx in range(10):
                if (value >> dx) & 1:
                    y = 12 + 8 + dy
                    framebuffer[1 + dx + (y // 8) * 128] |= 1 << (y % 8)
        self.assertFalse(saved_audit._has_file_icon(framebuffer))
        inverted = bytearray(1024)
        for dy, value in enumerate(saved_audit._FILE_ICON):
            for dx in range(10):
                if not ((value >> dx) & 1):
                    y = 12 + 8 + dy
                    inverted[1 + dx + (y // 8) * 128] |= 1 << (y % 8)
        self.assertTrue(saved_audit._has_file_icon(inverted))

    def test_named_file_selection_accounts_for_directories_and_sort_order(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("z-file", False), ("folder", True),
                                          ("a-file", False)]
        with (
            mock.patch.object(saved_audit, "_click") as click,
            mock.patch.object(saved_audit, "_frame", return_value=b"browser"),
            mock.patch.object(saved_audit, "_has_file_icon", return_value=True),
        ):
            self.assertTrue(saved_audit.select_named_file(client, "0:/RFID", "z-file"))
        click.assert_called_once_with(client, "down", 3)

    def test_nfc_saved_selection_skips_unsupported_files(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(nfc_audit, "select_first_file", return_value=True),
            mock.patch.object(nfc_audit, "_has_file_icon", return_value=True),
            mock.patch.object(nfc_audit, "_frame", return_value=b"browser-first"),
            mock.patch.object(nfc_audit, "_title_crc", return_value=42),
            mock.patch.object(nfc_audit, "_wait_change", side_effect=(
                b"unsupported", b"unsupported", b"browser-first", b"browser-second",
                b"actions", b"actions-next", b"actions",
            )),
            mock.patch.object(nfc_audit, "_click") as click,
        ):
            self.assertEqual(42, nfc_audit._select_saved(client))
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "back")))
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "up")))

    def test_reboot_audit_resets_settings_cursor_first(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_reboot_settings", return_value=client) as reopen,
            mock.patch.object(settings_audit, "_frame", return_value=b"frame"),
            mock.patch.object(settings_audit, "_click"),
            mock.patch.object(settings_audit, "_wait_change"),
            mock.patch.object(settings_audit, "_check_power_reboot_font"),
            mock.patch.object(settings_audit, "connect", return_value=client),
            mock.patch.object(settings_audit, "_open_main_menu", return_value=b"menu"),
        ):
            settings_audit._audit_power_reboot(client)
        reopen.assert_called_once_with(client)

    def test_reboot_audit_accepts_disconnect_during_reboot_request(self):
        client = mock.MagicMock()
        fresh = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_reboot_settings", return_value=client),
            mock.patch.object(settings_audit, "_frame", return_value=b"frame"),
            mock.patch.object(settings_audit, "_click",
                              side_effect=(None, None, None, None, OSError("disconnected"))),
            mock.patch.object(settings_audit, "_wait_change", return_value=b"confirmation"),
            mock.patch.object(settings_audit, "_check_power_reboot_font"),
            mock.patch.object(settings_audit, "connect", return_value=fresh) as reconnect,
            mock.patch.object(settings_audit, "_open_main_menu") as open_main,
        ):
            result = settings_audit._audit_power_reboot(client)
        self.assertIs(fresh, result)
        client.close.assert_called_once_with()
        reconnect.assert_called_once()
        open_main.assert_called_once_with(fresh)

    def test_reboot_audit_retries_main_menu_after_usb_teardown(self):
        client = mock.MagicMock()
        fresh = mock.MagicMock()
        retry = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_reboot_settings", return_value=client),
            mock.patch.object(settings_audit, "_frame", return_value=b"frame"),
            mock.patch.object(settings_audit, "_click"),
            mock.patch.object(settings_audit, "_wait_change", return_value=b"confirmation"),
            mock.patch.object(settings_audit, "_check_power_reboot_font"),
            mock.patch.object(settings_audit, "connect", side_effect=(fresh, retry)) as reconnect,
            mock.patch.object(settings_audit, "_open_main_menu",
                              side_effect=(OSError("USB teardown"), None)) as open_main,
        ):
            result = settings_audit._audit_power_reboot(client)
        self.assertIs(retry, result)
        fresh.close.assert_called_once_with()
        self.assertEqual(2, reconnect.call_count)
        self.assertEqual([mock.call(fresh), mock.call(retry)], open_main.call_args_list)

    def test_focused_power_reboot_visual_closes_reconnected_client(self):
        client = mock.MagicMock()
        fresh = mock.MagicMock()
        with mock.patch.object(settings_audit, "_audit_power_reboot",
                               return_value=fresh) as audit:
            result = hil.run_settings_power_reboot_visual(client, pathlib.Path("."))
        audit.assert_called_once_with(client, open_main=False)
        fresh.info.assert_called_once_with()
        fresh.close.assert_called_once_with()
        self.assertIn("font region", result)
        self.assertIn("settings-power-reboot-visual", {case.test_id for case in hil.CASES})

    def test_power_toggle_restores_original_frame(self):
        original, changed = b"original", b"changed"
        with (
            mock.patch.object(misc_audit, "_frame", return_value=original),
            mock.patch.object(misc_audit, "_wait_change",
                              side_effect=(changed, original, original)),
            mock.patch.object(misc_audit, "_click"),
        ):
            misc_audit._audit_power_toggle(mock.MagicMock(), 1)
        with (
            mock.patch.object(misc_audit, "_frame", return_value=original),
            mock.patch.object(misc_audit, "_wait_change", return_value=changed),
            mock.patch.object(misc_audit, "_click"),
        ):
            with self.assertRaisesRegex(AssertionError, "not restored"):
                misc_audit._audit_power_toggle(mock.MagicMock(), 1)

    def test_focused_ble_spam_starts_active_mode_before_dwell(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "open_bluetooth"),
            mock.patch.object(hil, "click") as click,
            mock.patch.object(hil, "capture", side_effect=(b"menu", b"picker", b"active")),
            mock.patch.object(hil, "capture_until_change",
                              side_effect=(b"active", b"stopped", b"picker",
                                           b"active", b"cleanup")) as transition,
            mock.patch.object(hil, "assert_title"),
            mock.patch.object(hil.time, "sleep") as sleep,
        ):
            result = hil.run_ble_spam(client, mock.MagicMock())
        self.assertIn("active stop/restart passed", result)
        self.assertEqual(5, transition.call_count)
        sleep.assert_called_once_with(17.0)
        self.assertEqual(
            [mock.call(client, "down", 5), mock.call(client, "ok"),
             mock.call(client, "ok")],
            click.call_args_list[:3],
        )

    def test_subghz_saved_layout_is_verified_before_actions(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "select_first_file", return_value=True),
            mock.patch.object(subghz_audit, "_click"),
            mock.patch.object(subghz_audit, "_frame", return_value=b"raw"),
            mock.patch.object(subghz_audit, "_title_crc", return_value=1234),
        ):
            self.assertEqual("raw", subghz_audit._select_saved(client, 1234))
        with (
            mock.patch.object(subghz_audit, "select_first_file", return_value=True),
            mock.patch.object(subghz_audit, "_click"),
            mock.patch.object(subghz_audit, "_frame", return_value=b"parsed"),
            mock.patch.object(subghz_audit, "_title_crc", return_value=5678),
        ):
            self.assertEqual("parsed", subghz_audit._select_saved(client, 1234))

    def test_subghz_send_peer_accepts_saved_browser_ancestor(self):
        client = mock.MagicMock()
        subghz_audit._saved_browser_title = 1234
        with (
            mock.patch.object(subghz_audit, "_read_raw_title", return_value=(client, 1)),
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_select_saved", return_value="parsed"),
            mock.patch.object(subghz_audit, "resume_targets",
                              return_value=(("Saved/Send to Peer", 1),)),
            mock.patch.object(subghz_audit, "_audit_path") as audit_path,
        ):
            subghz_audit._run_saved_actions(client)
        audit_path.assert_called_once_with(
            client, (1,), False, 8.0, reentry=False, ancestor_titles=(1234,),
        )

    def test_cycle_ap_accepts_identical_single_bssid_frame(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(wifi_audit, "_move_selection") as move,
            mock.patch.object(wifi_audit, "_frame", return_value=b"cycle"),
            mock.patch.object(wifi_audit, "_wait_change", return_value=b"cycle"),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            wifi_audit._audit_cycle_ap(client)
        move.assert_called_once_with(client, 5)
        click.assert_called_once_with(client, "ok")
        client.info.assert_called_once_with()

    def test_recursive_audits_exclude_auto_start_rf_actions(self):
        self.assertFalse(any(label.startswith("Attacks/") or "Flood" in label
                             for label, _path in wifi_audit.TOP_LEVEL_TARGETS))
        self.assertEqual({"Target/Handshake", "Target/Cycle AP"},
                         {label for label, _selection in wifi_audit.TARGET_ACTIONS})
        self.assertFalse(any(label == "BLE Advertise" or
                             (label.startswith("BLE Spam/") and
                              label != "BLE Spam/Unified picker")
                             for label, _path, _edit in bt_audit.TOP_LEVEL_TARGETS))

    def test_delete_actions_navigate_to_their_actual_indices(self):
        for module, expected in ((rfid_audit, 1), (nfc_audit, 1), (subghz_audit, 2)):
            source = pathlib.Path(module.__file__).read_text(encoding="utf-8")
            self.assertGreaterEqual(source.count('_click(client, "down", selection)'),
                                    expected)
        source = pathlib.Path(subghz_audit.__file__).read_text(encoding="utf-8")
        self.assertIn('_click(client, "down", 17)', source)


class TestResume(unittest.TestCase):
    def test_checkpoint_skips_passed_destinations_and_clears_on_success(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            m1_resume.start("demo", root, fresh=True)
            self.assertTrue(m1_resume.should_run("first"))
            m1_resume.log_pass("first")
            self.assertFalse(m1_resume.should_run("first"))
            m1_resume.start("demo", root)
            self.assertFalse(m1_resume.should_run("first"))
            self.assertTrue(m1_resume.should_run("second"))
            m1_resume.log_pass("second")
            m1_resume.finish(True)
            self.assertFalse((root / "demo-checkpoint.json").exists())

    def test_fresh_and_version_change_invalidate_checkpoint(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            m1_resume.start("demo", root, fresh=True)
            m1_resume.log_pass("first")
            path = root / "demo-checkpoint.json"
            m1_resume.start("demo", root, fresh=True)
            self.assertFalse(path.exists())
            self.assertTrue(m1_resume.should_run("first"))
            path.write_text('{"format":"1","version":"stale","passed":["first"]}',
                            encoding="utf-8")
            m1_resume.start("demo", root)
            self.assertTrue(m1_resume.should_run("first"))
            m1_resume.finish(False)

    def test_unstarted_logging_is_safe_for_host_tests(self):
        m1_resume.finish(False)
        self.assertTrue(m1_resume.should_run("anything"))
        m1_resume.log_pass("anything")

    def test_failure_preserves_only_passed_destinations(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            m1_resume.start("demo", root, fresh=True)
            m1_resume.log_pass("first")
            m1_resume.finish(False)
            self.assertTrue((root / "demo-checkpoint.json").exists())
            m1_resume.start("demo", root)
            self.assertEqual(["second"], m1_resume.resume_targets(["first", "second"]))
            m1_resume.finish(False)

    def test_sequential_editors_advance_without_retesting_passed_steps(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_click") as click,
            mock.patch.object(subghz_audit, "_frame"),
            mock.patch.object(subghz_audit, "should_run",
                              side_effect=(False, True, False)) as should_run,
            mock.patch.object(subghz_audit, "log_pass") as log_pass,
        ):
            self.assertIs(client, subghz_audit._run_keeloq_editor_chain(client))
        self.assertEqual(
            [mock.call(f"Add Manually/{label} (cancel)")
             for label in subghz_audit.KEELOQ_EDITOR_CHAIN],
            should_run.call_args_list,
        )
        log_pass.assert_called_once_with("Add Manually/Set Counter (cancel)")
        self.assertEqual(7, click.call_count)

    def test_unrelated_audit_changes_do_not_invalidate_checkpoint(self):
        names = {path.name for path in m1_resume._source_paths("nfc-menu-audit")}
        self.assertIn("m1_nfc_menu_audit.py", names)
        self.assertIn("m1_saved_item_audit.py", names)
        self.assertIn("m1_hil.py", names)
        self.assertIn("m1_hil_test.py", names)
        self.assertNotIn("m1_subghz_menu_audit.py", names)

    def test_tx_checkpoint_hash_includes_traversal_helpers_only_for_tx_audit(self):
        tx_names = {path.name for path in m1_resume._source_paths("tx-menu-audit")}
        self.assertTrue({
            "m1_misc_menu_audit.py",
            "m1_nfc_menu_audit.py",
            "m1_subghz_menu_audit.py",
        }.issubset(tx_names))
        nfc_names = {path.name for path in m1_resume._source_paths("nfc-menu-audit")}
        self.assertNotIn("m1_subghz_menu_audit.py", nfc_names)

    def test_ux_audit_reruns_checkpointed_destinations_without_results(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            version = m1_resume._version("demo")
            m1_resume.start("demo", root, fresh=True)
            m1_resume.log_pass("first")
            m1_resume.finish(False)

            m1_resume.start("demo", root)
            m1_ux_audit.start("demo", root, enabled=True, version=version)
            self.assertEqual(["first"], m1_resume.resume_targets(["first"]))
            m1_resume.finish(False)
            m1_ux_audit.finish()

    def test_ux_audit_skips_checkpointed_destinations_with_results(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            version = m1_resume._version("demo")
            m1_resume.start("demo", root, fresh=True)
            m1_resume.log_pass("first")
            m1_resume.finish(False)
            m1_ux_audit.start("demo", root, enabled=True, version=version)
            m1_ux_audit._state["results"].append(
                {"label": "first", "findings": []}
            )

            m1_resume.start("demo", root)
            self.assertEqual([], m1_resume.resume_targets(["first"]))
            m1_resume.finish(False)
            m1_ux_audit.finish()

    def test_actual_misc_labels_survive_checkpoint_reload(self):
        groups = (
            misc_audit.IR_TARGETS,
            misc_audit.IR_SAVED_ACTIONS,
            misc_audit.CUSTOM_REMOTE_ACTIONS,
            misc_audit.CUSTOM_BUTTON_ACTIONS,
            misc_audit.GPIO_TARGETS,
        )
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            for targets in groups:
                with self.subTest(label=targets[0][0]):
                    m1_resume.start("misc-menu-audit", root, fresh=True)
                    m1_resume.log_pass(targets[0][0])
                    m1_resume.finish(False)
                    m1_resume.start("misc-menu-audit", root)
                    remaining = m1_resume.resume_targets(targets)
                    self.assertNotIn(targets[0][0], {target[0] for target in remaining})
                    self.assertIn(targets[1][0], {target[0] for target in remaining})
                    m1_resume.finish(False)

    def test_add_manually_defaults_to_representatives_with_full_opt_in(self):
        with mock.patch.dict(subghz_audit.os.environ, {}, clear=True):
            targets = subghz_audit.add_manually_targets()
            self.assertEqual(2, len(targets))
            self.assertEqual("Add Manually/CAME Atomo 433 editor (cancel)", targets[0][0])
            self.assertEqual("Add Manually/KeeLoq 433 editor (cancel)", targets[1][0])
        with mock.patch.dict(subghz_audit.os.environ,
                             {"M1_SUBGHZ_FULL_ADD_MANUALLY": "1"}, clear=True):
            self.assertEqual(20, len(subghz_audit.add_manually_targets()))

    def test_completed_manual_editor_is_skipped_after_checkpoint_reload(self):
        with tempfile.TemporaryDirectory() as directory:
            root = pathlib.Path(directory)
            targets = subghz_audit.ADD_MANUALLY_TARGETS
            self.assertEqual("Add Manually/CAME Atomo 433 editor (cancel)", targets[0][0])
            m1_resume.start("subghz-menu-audit", root, fresh=True)
            m1_resume.log_pass(targets[0][0])
            m1_resume.finish(False)
            m1_resume.start("subghz-menu-audit", root)
            remaining = m1_resume.resume_targets(targets)
            self.assertNotIn(targets[0][0], {target[0] for target in remaining})
            self.assertIn(targets[1][0], {target[0] for target in remaining})
            m1_resume.finish(False)

    def test_moreraw_skip_matches_saved_file_type(self):
        client = mock.MagicMock()
        for kind, expected, unexpected in (
            ("raw", "Saved actions", "MoreRAW actions"),
            ("parsed", "MoreRAW actions", "Saved actions"),
        ):
            with self.subTest(kind=kind):
                with (
                    mock.patch.object(subghz_audit, "_read_raw_title", return_value=(client, 1)),
                    mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
                    mock.patch.object(subghz_audit, "_select_saved", return_value=kind),
                    mock.patch.object(subghz_audit, "resume_targets", return_value=[]),
                ):
                    _client, skipped = subghz_audit._run_saved_actions(client)
            self.assertTrue(any(item.startswith(expected) for item in skipped))
            self.assertFalse(any(item.startswith(unexpected) for item in skipped))


class TestTransmitReview(unittest.TestCase):
    def test_playlist_requires_start_and_bounded_stop(self):
        client = mock.MagicMock()
        state = {"client": client}
        with (
            mock.patch.object(tx_audit, "should_run", side_effect=(True, False, False, False)),
            mock.patch.object(tx_audit, "_reboot_menu", return_value=client),
            mock.patch.object(tx_audit, "select_first_file", return_value=True),
            mock.patch.object(tx_audit, "_frame", side_effect=(b"ready", b"stopped")),
            mock.patch.object(tx_audit, "_wait_change", side_effect=(b"active", b"stopped")),
            mock.patch.object(tx_audit, "_click") as click,
            mock.patch.object(tx_audit.m1_ux_audit, "observe") as observe,
            mock.patch.object(tx_audit, "log_pass"),
        ):
            tx_audit._run_subghz(state)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "ok")))
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "back")))
        observe.assert_called_once_with(b"active")

    def test_pager_tx_opt_in_covers_both_protocols(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(tx_audit, "_reboot_menu", return_value=client),
            mock.patch.object(tx_audit, "_frame", return_value=b"ready"),
            mock.patch.object(tx_audit, "_wait_change", side_effect=(b"sending", b"result") * 2) as wait_change,
            mock.patch.object(tx_audit, "_click") as click,
            mock.patch.object(tx_audit.m1_ux_audit, "observe") as observe,
            mock.patch.object(tx_audit, "log_pass") as log_pass,
        ):
            state = {"client": client}
            self.assertIs(client, tx_audit._run_pager_tx(state, False))
            self.assertIs(client, tx_audit._run_pager_tx(state, True))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "down", 5)))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "down", 6)))
        self.assertEqual(2, observe.call_count)
        self.assertEqual(2, log_pass.call_count)
        self.assertEqual(4, wait_change.call_count)

    def test_subghz_pager_reconnect_replaces_shared_client(self):
        original = mock.MagicMock()
        latest = mock.MagicMock()
        state = {"client": original}
        with (
            mock.patch.object(tx_audit, "resume_targets", return_value=[]),
            mock.patch.object(tx_audit, "should_run",
                              side_effect=lambda label: label == "POCSAG/FLEX/POCSAG TX"),
            mock.patch.object(tx_audit, "_run_pager_tx", return_value=latest) as pager,
            mock.patch.object(tx_audit, "log_pass"),
        ):
            tx_audit._run_subghz(state)
        pager.assert_called_once_with(state, False)
        self.assertIs(latest, state["client"])

    def test_pager_helper_updates_client_before_failure(self):
        original = mock.MagicMock()
        latest = mock.MagicMock()
        state = {"client": original}
        with (
            mock.patch.object(tx_audit, "_reboot_menu", return_value=latest),
            mock.patch.object(tx_audit, "_click", side_effect=RuntimeError("injected")),
        ):
            with self.assertRaisesRegex(RuntimeError, "injected"):
                tx_audit._run_pager_tx(state, False)
        self.assertIs(latest, state["client"])

    def test_cleanup_closes_latest_reconnected_client(self):
        original = mock.MagicMock()
        latest = mock.MagicMock()

        def reconnect_then_fail(state):
            state["client"] = latest
            raise RuntimeError("interrupt")

        with mock.patch.object(tx_audit, "_run_wifi", side_effect=reconnect_then_fail):
            with self.assertRaisesRegex(RuntimeError, "interrupt"):
                tx_audit.run(original)
        latest.close.assert_called_once_with()
        original.close.assert_not_called()

    def test_lcd_destination_is_observed_before_navigation(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_frame", return_value=b"lcd"),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click"),
            mock.patch.object(settings_audit, "_wait_title", return_value=b"lcd"),
            mock.patch.object(settings_audit.m1_ux_audit, "observe") as observe,
        ):
            settings_audit._audit_lcd_row(client, 0)
        observe.assert_called_once_with(b"lcd")
    def test_show_keys_toggle_is_reenabled_and_restored(self):
        original, changed = b"original", b"changed"
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_frame", return_value=original),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click") as click,
            mock.patch.object(settings_audit, "_wait_change",
                              side_effect=[b"row12", changed, b"row12"]),
            mock.patch.object(settings_audit, "_wait_title", return_value=original),
        ):
            settings_audit._audit_lcd_row(client, 12)
        click.assert_has_calls([mock.call(client, "up", 2),
                                mock.call(client, "right"), mock.call(client, "left")])
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "up", 2)))

    def test_text_scroll_toggle_is_changed_and_restored(self):
        original, changed = b"original", b"changed"
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_frame", return_value=original),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click") as click,
            mock.patch.object(settings_audit, "_wait_change",
                              side_effect=[f"row{i}".encode() for i in range(13)] +
                                          [changed, b"row12"]),
            mock.patch.object(settings_audit, "_wait_title", return_value=original),
        ):
            settings_audit._audit_lcd_row(client, 13)
        click.assert_has_calls([mock.call(client, "right"), mock.call(client, "left")])

    def test_show_keys_rejects_unchanged_navigation(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_frame", return_value=b"original"),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click") as click,
            mock.patch.object(settings_audit, "_wait_change", return_value=b"original"),
        ):
            with self.assertRaisesRegex(AssertionError, "Show Keys row navigation did not change"):
                settings_audit._audit_lcd_row(client, 12)
        self.assertNotIn(mock.call(client, "right"), click.call_args_list)
        self.assertNotIn(mock.call(client, "left"), click.call_args_list)

    def test_color_editor_is_opened_and_cancelled_without_editing(self):
        client = mock.MagicMock()
        transitions = [b"row1", b"row2", b"row3", b"editor", b"cancelled"]
        with (
            mock.patch.object(settings_audit, "_frame", return_value=b"settings"),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click") as click,
            mock.patch.object(settings_audit, "_wait_change", side_effect=transitions),
            mock.patch.object(settings_audit, "_wait_title", return_value=b"settings"),
            mock.patch.object(settings_audit.m1_ux_audit, "observe") as observe,
        ):
            settings_audit._audit_color_editor(client, 3)
        observe.assert_called_once_with(b"editor")
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "ok")))

    def test_text_size_cycles_visible_settings_and_restores(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(settings_audit, "_reboot_settings", return_value=client),
            mock.patch.object(settings_audit, "_open_lcd_row", return_value=b"small"),
            mock.patch.object(settings_audit, "_frame", return_value=b"settings"),
            mock.patch.object(settings_audit, "_title_crc", return_value=1),
            mock.patch.object(settings_audit, "_click") as click,
            mock.patch.object(settings_audit, "_wait_change",
                              side_effect=[b"medium", b"medium-scrolled", b"medium-reentry"] +
                                          [f"row{i}".encode() for i in range(7)] +
                                          [b"large", b"small"]),
            mock.patch.object(settings_audit, "_wait_title", return_value=b"settings"),
            mock.patch("m1_text_scroll_audit._selected_row_crc",
                       side_effect=lambda frame: settings_audit.MEDIUM_TEXT_SIZE_ROW_CRC
                       if frame == b"medium" else 0),
        ):
            result = settings_audit.run_text_size(client)
        self.assertIn("selected-label animation", result)
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "right")))
        click.assert_any_call(client, "back")
        client.info.assert_called_once_with()

    def test_show_keys_case_is_registered(self):
        ids = {case.test_id for case in hil.CASES}
        self.assertIn("settings-show-keys", ids)
        self.assertIn("settings-text-size", ids)
        self.assertIn("settings-text-scroll", ids)

    def test_subghz_guided_capture_cases_are_registered(self):
        ids = {case.test_id for case in hil.CASES}
        self.assertIn("subghz-smart-scan-config", ids)
        self.assertIn("subghz-proto-pirate-scan-config", ids)
        self.assertIn("subghz-weather-station-rx", ids)
        self.assertIn("subghz-tpms-lifecycle", ids)
        self.assertIn("subghz-read-hopper", ids)
        self.assertIn("subghz-read-raw-start", ids)
        self.assertIn("subghz-fsk-tuner-stability", ids)
        for profile in ("am270", "am650", "fm476", "fm12k", "msk100k", "gfsk10k", "fm24k", "hondafm"):
            self.assertIn(f"subghz-{profile}-rx", ids)
        self.assertIn("subghz-pager-profiles", ids)
        self.assertEqual(hil.SUBGHZ_MOD_PRESET_COUNT, 9)

    @staticmethod
    def weather_test_frame(selected=False):
        frame = bytearray(1024)
        frame[2] = 0x55
        if selected:
            for y in range(14, 26):
                for x in (0, 127):
                    frame[x + (y // 8) * 128] |= 1 << (y % 8)
        return bytes(frame)

    def test_weather_decode_requires_stable_decoded_list_evidence(self):
        client = mock.MagicMock()
        initial = self.weather_test_frame()
        partial_redraw = bytearray(initial)
        partial_redraw[256] ^= 1
        client.request.side_effect = [bytes(partial_redraw)]
        with (
            mock.patch.object(hil.time, "monotonic", side_effect=[0.0, 2.0]),
            mock.patch.object(hil.time, "sleep"),
        ):
            with self.assertRaisesRegex(AssertionError, "bounded receive window"):
                hil.wait_for_weather_decode(client, initial, timeout_s=1.0)

    def test_weather_decode_requires_two_selected_list_frames(self):
        client = mock.MagicMock()
        initial = self.weather_test_frame()
        selected = self.weather_test_frame(selected=True)
        client.request.side_effect = [initial, selected, selected]
        with (
            mock.patch.object(hil.time, "monotonic", return_value=0.0),
            mock.patch.object(hil.time, "sleep"),
        ):
            hil.wait_for_weather_decode(client, initial, timeout_s=1.0)
        self.assertEqual(3, client.request.call_count)

    def test_weather_decode_rejects_stale_selected_history(self):
        client = mock.MagicMock()
        selected = self.weather_test_frame(selected=True)
        with mock.patch.object(hil.time, "monotonic", side_effect=[0.0, 2.0]):
            with self.assertRaisesRegex(AssertionError, "bounded receive window"):
                hil.wait_for_weather_decode(client, selected, timeout_s=1.0)
        client.request.assert_not_called()

    def test_weather_station_case_checks_identities_without_recording_sensor_data(self):
        client = mock.MagicMock()
        menu = self.weather_test_frame()
        receiver = self.weather_test_frame(selected=True)
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture") as capture,
            mock.patch.object(hil, "weather_frame", side_effect=[menu] + [receiver] * 32),
            mock.patch.object(hil, "wait_for_weather_receiver", return_value=receiver) as wait_receiver,
            mock.patch.object(hil, "wait_for_weather_menu", return_value=menu) as wait_menu,
            mock.patch.object(hil, "weather_hopping_enabled", return_value=False) as hopping,
            mock.patch.object(hil, "set_weather_hopping") as set_hopping,
            mock.patch.object(hil, "wait_for_weather_decode") as decode,
            mock.patch.object(hil, "click") as click,
        ):
            result = hil.run_subghz_weather_station(client, pathlib.Path("."))
        self.assertEqual("weather station decoded with hopping off and on; station data was not recorded", result)
        capture.assert_not_called()
        hopping.assert_called_once()
        self.assertEqual(2, decode.call_count)
        set_hopping.assert_has_calls([
            mock.call(client, False), mock.call(client, True), mock.call(client, False)
        ])
        self.assertEqual(hil.bottom_crc(receiver), wait_receiver.call_args_list[-1].kwargs["expected_bottom"])
        click.assert_has_calls([mock.call(client, "down", 8),
                                mock.call(client, "ok"), mock.call(client, "left"),
                                mock.call(client, "down"), mock.call(client, "back"),
                                mock.call(client, "back"), mock.call(client, "ok"),
                                mock.call(client, "left"), mock.call(client, "down"),
                                mock.call(client, "back"), mock.call(client, "back"),
                                mock.call(client, "ok"), mock.call(client, "back")])
        self.assertEqual(3, client.info.call_count)

    def test_weather_station_selects_fixed_frequency_and_restores_enabled_hopper(self):
        client = mock.MagicMock()
        menu = self.weather_test_frame()
        receiver = self.weather_test_frame(selected=True)
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture") as capture,
            mock.patch.object(hil, "weather_frame", side_effect=[menu] + [receiver] * 32),
            mock.patch.object(hil, "wait_for_weather_receiver", return_value=receiver),
            mock.patch.object(hil, "wait_for_weather_menu", return_value=menu),
            mock.patch.object(hil, "weather_hopping_enabled", return_value=True),
            mock.patch.object(hil, "set_weather_hopping") as set_hopping,
            mock.patch.object(hil, "wait_for_weather_decode") as decode,
            mock.patch.object(hil, "click") as click,
        ):
            hil.run_subghz_weather_station(client, pathlib.Path("."))
        capture.assert_not_called()
        self.assertEqual(2, decode.call_count)
        set_hopping.assert_has_calls([
            mock.call(client, False), mock.call(client, True)
        ])
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "left")))
        self.assertEqual(3, click.call_args_list.count(mock.call(client, "down")))
        self.assertEqual(3, client.info.call_count)

    def assert_weather_restoration_after_verification_failure(self, original, failing_call):
        client = mock.MagicMock()
        menu = self.weather_test_frame()
        receiver = self.weather_test_frame(selected=True)
        toggles = []

        def set_hopping(_client, enabled):
            toggles.append(enabled)
            if len(toggles) == failing_call:
                raise AssertionError("verification failed")

        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "weather_frame", side_effect=[menu] + [receiver] * 32),
            mock.patch.object(hil, "wait_for_weather_receiver", return_value=receiver),
            mock.patch.object(hil, "wait_for_weather_menu", return_value=menu),
            mock.patch.object(hil, "weather_hopping_enabled", return_value=original),
            mock.patch.object(hil, "set_weather_hopping", side_effect=set_hopping),
            mock.patch.object(hil, "wait_for_weather_decode"),
            mock.patch.object(hil, "click"),
        ):
            with self.assertRaisesRegex(AssertionError, "verification failed"):
                hil.run_subghz_weather_station(client, pathlib.Path("."))
        self.assertEqual(original, toggles[-1])

    def test_weather_restores_original_after_disable_verification_failure(self):
        self.assert_weather_restoration_after_verification_failure(False, 1)

    def test_weather_restores_original_after_enable_verification_failure(self):
        self.assert_weather_restoration_after_verification_failure(True, 2)

    def test_weather_hopping_uses_config_value_not_frequency_motion(self):
        frame = self.weather_test_frame()
        with mock.patch.object(hil, "weather_hopping_crc", side_effect=[0x8C1E8DDC, 0x6B03AD40, 0]):
            self.assertTrue(hil.weather_hopping_enabled(frame))
            self.assertFalse(hil.weather_hopping_enabled(frame))
            with self.assertRaisesRegex(AssertionError, "Hopping value"):
                hil.weather_hopping_enabled(frame)

    def test_weather_live_case_is_opt_in(self):
        self.assertIn("subghz-weather-station-rx", hil.OPT_IN_CASE_IDS)
        default_ids = {case.test_id for case in hil.select_cases(hil.CASES, None)}
        explicit_ids = {case.test_id for case in hil.select_cases(
            hil.CASES, ["subghz-weather-station-rx"])}
        self.assertNotIn("subghz-weather-station-rx", default_ids)
        self.assertIn("subghz-weather-station-rx", explicit_ids)

    def test_tpms_lifecycle_case_uses_focused_receiver_audit(self):
        client = mock.MagicMock()
        with mock.patch.object(hil, "audit_subghz_receiver_config",
                               return_value=client) as audit:
            result = hil.run_subghz_tpms_lifecycle(client, pathlib.Path("."))
        audit.assert_called_once_with(client, 7)
        client.info.assert_called_once_with()
        self.assertEqual("TPMS receiver configuration, exit, and re-entry passed", result)

    def test_weather_station_case_cleans_up_when_decode_fails(self):
        client = mock.MagicMock()
        menu = self.weather_test_frame()
        receiver = self.weather_test_frame(selected=True)
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture") as capture,
            mock.patch.object(hil, "weather_frame", side_effect=[menu] + [receiver] * 32),
            mock.patch.object(hil, "wait_for_weather_receiver", return_value=receiver),
            mock.patch.object(hil, "wait_for_weather_menu", return_value=menu) as wait_menu,
            mock.patch.object(hil, "weather_hopping_enabled", return_value=False),
            mock.patch.object(hil, "wait_for_weather_decode",
                              side_effect=AssertionError("no weather station decoded")),
            mock.patch.object(hil, "click") as click,
        ):
            with self.assertRaisesRegex(AssertionError, "no weather station decoded"):
                hil.run_subghz_weather_station(client, pathlib.Path("."))
        capture.assert_not_called()
        self.assertEqual(2, wait_menu.call_count)
        self.assertEqual(mock.call(client, "back"), click.call_args_list[-1])

    def test_weather_station_polling_timeout_identifies_receive_stage(self):
        client = mock.MagicMock()
        initial = self.weather_test_frame()
        client.request.side_effect = [TimeoutError("private response bytes")] * 3
        with self.assertRaisesRegex(AssertionError,
                                    "^weather receive polling: response timed out$"):
            hil.wait_for_weather_decode(client, initial)

    def test_weather_polling_retries_one_rpc_timeout(self):
        client = mock.MagicMock()
        frame = self.weather_test_frame()
        client.request.side_effect = [TimeoutError("transient"), frame]
        self.assertEqual(frame, hil.weather_frame(client))
        self.assertEqual(2, client.request.call_count)

    def test_weather_station_exit_timeout_is_not_reported_as_decode_failure(self):
        client = mock.MagicMock()
        menu = self.weather_test_frame()
        receiver = self.weather_test_frame(selected=True)
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture") as capture,
            mock.patch.object(hil, "weather_frame", side_effect=[menu] + [receiver] * 32),
            mock.patch.object(hil, "wait_for_weather_receiver", return_value=receiver),
            mock.patch.object(hil, "weather_hopping_enabled", return_value=False),
            mock.patch.object(hil, "wait_for_weather_decode"),
            mock.patch.object(hil, "click",
                              side_effect=[None, None, None, None, None,
                                           TimeoutError("private response bytes")] + [None] * 12),
        ):
            with self.assertRaisesRegex(AssertionError,
                                        "^weather station exit: response timed out$"):
                hil.run_subghz_weather_station(client, pathlib.Path("."))
        capture.assert_not_called()

    def test_weather_decode_wait_is_bounded(self):
        client = mock.MagicMock()
        initial = self.weather_test_frame()
        with mock.patch.object(hil.time, "monotonic", side_effect=[0.0, 2.0]):
            with self.assertRaisesRegex(AssertionError, "bounded receive window"):
                hil.wait_for_weather_decode(client, initial, timeout_s=1.0)
        client.request.assert_not_called()

    def test_proto_pirate_scan_toggles_and_restores_both_rows(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "click") as click,
            mock.patch.object(hil, "capture",
                              side_effect=[b"one", b"changed", b"one",
                                           b"two", b"changed", b"two"]),
        ):
            hil.run_subghz_proto_pirate_scan_config(client, pathlib.Path("."))
        self.assertEqual(4, click.call_args_list.count(mock.call(client, "right")))
        client.info.assert_called_once_with()

    def test_proto_pirate_scan_restores_after_capture_failure(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "click") as click,
            mock.patch.object(hil, "capture", side_effect=[b"before", RuntimeError("capture")]),
        ):
            with self.assertRaisesRegex(RuntimeError, "capture"):
                hil.run_subghz_proto_pirate_scan_config(client, pathlib.Path("."))
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "right")))

    def test_proto_pirate_recovery_case_is_bounded_and_reentrant(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "_reboot_menu", return_value=client) as reboot,
            mock.patch.object(hil, "_audit_path") as audit,
        ):
            result = hil.run_subghz_proto_pirate_recovery(client, pathlib.Path("."))
        self.assertIn("re-entry passed", result)
        self.assertEqual(2, reboot.call_count)
        self.assertEqual([
            mock.call(client, (4, 5, 6), False, 8.0),
            mock.call(client, (4, 5, 6), False, 8.0),
        ], audit.call_args_list)
        self.assertIn("subghz-proto-pirate-recovery",
                      {case.test_id for case in hil.CASES})


    def test_pager_profile_case_reenters_every_modem(self):
        client = mock.MagicMock()

        def frame(_client, _artifacts, prefix):
            value = int(prefix.rsplit("-", 1)[1]) if prefix.startswith(("pager-profile-", "pager-receiver-")) else 0
            return bytes([value]) * 1024

        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture", side_effect=frame),
            mock.patch.object(hil, "click") as click,
            mock.patch.object(hil.time, "sleep", return_value=None),
        ):
            result = hil.run_subghz_pager_profiles(client, pathlib.Path("."))
        self.assertIn("live RF decoding not exercised", result)
        self.assertEqual(6, client.info.call_count)
        self.assertEqual(6, click.call_args_list.count(mock.call(client, "down")))
        self.assertEqual(6, click.call_args_list.count(mock.call(client, "down", 2)))
        self.assertEqual(0, click.call_args_list.count(mock.call(client, "up", 2)))
        self.assertEqual(5, click.call_args_list.count(mock.call(client, "right")))
        self.assertEqual(0, click.call_args_list.count(mock.call(client, "left")))
        self.assertEqual(14, click.call_args_list.count(mock.call(client, "back")))

    def test_flex4_tx_rx_case_covers_both_rates_and_is_opt_in(self):
        client = mock.MagicMock()
        client.request.return_value = b"FLEX4 LOOPBACK OK"
        frames = (bytes([value]) * 1024 for value in range(1, 255))
        with (
            mock.patch.object(hil, "reboot_subghz_menu", return_value=client),
            mock.patch.object(hil, "capture", side_effect=lambda *_args: next(frames)),
            mock.patch.object(hil, "click") as click,
        ):
            result = hil.run_subghz_flex4_tx_rx(client, pathlib.Path("."))
        self.assertIn("not self-RF reception", result)
        self.assertEqual(2, client.info.call_count)
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "right", 2)))
        self.assertEqual(1, click.call_args_list.count(mock.call(client, "right", 3)))
        cli_commands = [call.args[2] for call in client.request.call_args_list]
        self.assertEqual([b"mtest 65 3200", b"mtest 65 6400"], cli_commands)
        self.assertIn("subghz-flex4-tx-rx", hil.OPT_IN_CASE_IDS)
        self.assertIn("subghz-flex4-tx-rx", {case.test_id for case in hil.CASES})

    def test_pager_config_audit_enters_changes_and_leaves(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_click") as click,
            mock.patch.object(subghz_audit, "_frame", return_value=b"frame"),
        ):
            subghz_audit._audit_pager_config(client)
        self.assertEqual([
            mock.call(client, "down", 5),
            mock.call(client, "ok"),
            mock.call(client, "ok"),
            mock.call(client, "back"),
            mock.call(client, "down", 2),
            mock.call(client, "ok"),
            mock.call(client, "down"),
            mock.call(client, "right"),
            mock.call(client, "down", 2),
            mock.call(client, "right", 2),
            mock.call(client, "down"),
            mock.call(client, "right", 3),
            mock.call(client, "back"),
            mock.call(client, "back"),
        ], click.call_args_list)

    def test_pager_tx_review_audit_cancels_before_rf(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_click") as click,
            mock.patch.object(subghz_audit, "_frame", return_value=b"frame"),
        ):
            subghz_audit._audit_pager_tx_review(client)
        self.assertEqual([
            mock.call(client, "down", 5),
            mock.call(client, "ok"),
            mock.call(client, "down"),
            mock.call(client, "ok"),
            mock.call(client, "down", 6),
            mock.call(client, "ok"),
            mock.call(client, "left"),
            mock.call(client, "back"),
        ], click.call_args_list)

    def test_protocol_filter_title_ignores_only_the_dynamic_count(self):
        first = bytearray(1024)
        second = bytearray(1024)
        first[68] = 1
        second[68] = 2
        self.assertEqual(subghz_audit._protocol_filter_title_crc(bytes(first)),
                         subghz_audit._protocol_filter_title_crc(bytes(second)))
        second[67] = 1
        self.assertNotEqual(subghz_audit._protocol_filter_title_crc(bytes(first)),
                            subghz_audit._protocol_filter_title_crc(bytes(second)))

    def test_protocol_filter_audit_uses_row_12_and_verifies_destination(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(subghz_audit, "_reboot_menu", return_value=client),
            mock.patch.object(subghz_audit, "_click") as click,
            mock.patch.object(subghz_audit, "_frame", return_value=bytes(1024)),
            mock.patch.object(subghz_audit, "_title_crc",
                              return_value=subghz_audit.PROTOCOL_FILTER_TITLE_CRC),
        ):
            subghz_audit._audit_protocol_filter(client)
        self.assertEqual([
            mock.call(client, "ok"),
            mock.call(client, "left"),
            mock.call(client, "down", 12),
            mock.call(client, "ok"),
            mock.call(client, "back"),
        ], click.call_args_list)


class TestScreenTransitions(unittest.TestCase):
    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.capture", side_effect=[b"old", b"old", b"new"])
    def test_stale_frames_are_ignored_until_transition(self, capture, _sleep):
        actual = hil.capture_until_change(None, pathlib.Path("."), "scene", b"old", 1.0)
        self.assertEqual(actual, b"new")
        self.assertEqual(capture.call_count, 3)

    @mock.patch("m1_hil_test.time.monotonic", side_effect=[0.0, 2.0])
    @mock.patch("m1_hil_test.capture", return_value=b"same")
    def test_unchanged_screen_times_out(self, _capture, _monotonic):
        with self.assertRaisesRegex(AssertionError, "did not change"):
            hil.capture_until_change(None, pathlib.Path("."), "scene", b"same", 1.0)

    @mock.patch("m1_hil_test.title_crc", side_effect=[10, 10, 10, 11])
    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.capture", side_effect=[b"old", b"old", b"new"])
    def test_hopper_waits_for_frequency_not_rssi_changes(self, capture, _sleep, _crc):
        actual = hil.capture_until_title_change(None, pathlib.Path("."), "hopper", b"old", 1.0)
        self.assertEqual(actual, b"new")
        self.assertEqual(capture.call_count, 3)

    def test_profile_read_failure_restores_original_modulation(self):
        client = mock.MagicMock()
        client.info.side_effect = RuntimeError("injected RPC failure")
        with (
            mock.patch.object(hil, "open_subghz_read") as open_read,
            mock.patch.object(hil, "click"),
            mock.patch.object(hil, "capture", side_effect=[b"original", b"configured", b"stable"]),
            mock.patch.object(hil, "config_modulation_crc", return_value=1234),
            mock.patch.object(hil, "config_set_modulation") as set_modulation,
            mock.patch.object(hil.time, "sleep"),
        ):
            with self.assertRaisesRegex(RuntimeError, "injected RPC failure"):
                hil.run_subghz_profile_stability(client, pathlib.Path("."), 0)
        self.assertEqual(2, open_read.call_count)
        self.assertEqual(2, set_modulation.call_count)
        self.assertEqual(1234, set_modulation.call_args_list[-1].args[3])

    def test_tuner_failure_leaves_tuner_and_restores_original_modulation(self):
        client = mock.MagicMock()
        client.info.side_effect = RuntimeError("injected RPC failure")
        with (
            mock.patch.object(hil, "open_subghz_read") as open_read,
            mock.patch.object(hil, "click") as click,
            mock.patch.object(hil, "capture", side_effect=[b"original", b"stable"]),
            mock.patch.object(hil, "config_modulation_crc", return_value=5678),
            mock.patch.object(hil, "config_set_modulation") as set_modulation,
            mock.patch.object(hil.time, "sleep"),
        ):
            with self.assertRaisesRegex(RuntimeError, "injected RPC failure"):
                hil.run_subghz_fsk_tuner_stability(client, pathlib.Path("."))
        self.assertEqual(2, open_read.call_count)
        self.assertEqual(5678, set_modulation.call_args_list[-1].args[3])
        self.assertIn(mock.call(client, "back", 3), click.call_args_list)

    def test_connect_retries_until_rpc_is_ready(self):
        fresh = mock.MagicMock()
        with (
            mock.patch.object(driver, "M1Hil", side_effect=[TimeoutError(), fresh]) as construct,
            mock.patch.object(driver.time, "sleep") as sleep,
        ):
            client = driver.connect("TEST", 115200, timeout=1)
        self.assertIs(client, fresh)
        self.assertEqual(2, construct.call_count)
        sleep.assert_called_once_with(1)

    def test_modulation_cleanup_recovers_navigation_with_reboot_and_reconnect(self):
        client = mock.MagicMock()
        client.port.port = "TEST"
        client.port.baudrate = 115200
        fresh = mock.MagicMock()
        click_calls = 0

        def fail_first_click(*_args):
            nonlocal click_calls
            click_calls += 1
            if click_calls == 1:
                raise RuntimeError("injected navigation failure")

        with (
            mock.patch.object(hil, "click", side_effect=fail_first_click) as click,
            mock.patch.object(hil, "open_subghz_read") as open_read,
            mock.patch.object(hil, "config_set_modulation") as set_modulation,
            mock.patch.object(hil, "connect", return_value=fresh) as reconnect,
            mock.patch.object(hil, "_open_main_menu") as menu_ready,
            mock.patch.object(hil.time, "sleep") as sleep,
        ):
            hil.restore_subghz_modulation(client, pathlib.Path("."), 2468, "read")
        client.request.assert_called_once_with(0x05, timeout=5)
        client.close.assert_called_once_with()
        reconnect.assert_called_once_with("TEST", 115200, timeout=20)
        sleep.assert_not_called()
        self.assertIs(client.port, fresh.port)
        self.assertEqual(fresh.sequence, client.sequence)
        menu_ready.assert_called_once_with(client)
        open_read.assert_called_once_with(client)
        set_modulation.assert_called_once_with(
            client, pathlib.Path("."), "subghz-restore-mod", 2468
        )

    def test_hopper_uses_fresh_baselines_after_enable_and_reentry(self):
        client = mock.MagicMock()
        frames = [
            b"initial", b"initial-later", b"active-baseline",
            b"reentry-baseline",
        ]
        with (
            mock.patch.object(hil, "open_subghz_read"),
            mock.patch.object(hil, "click"),
            mock.patch.object(hil, "capture", side_effect=frames),
            mock.patch.object(hil, "title_crc", side_effect=[10, 10]),
            mock.patch.object(hil, "capture_until_title_change",
                              side_effect=[b"active-next", b"reentry-next"]) as wait_change,
            mock.patch.object(hil.time, "sleep"),
        ):
            hil.run_subghz_read_hopper(client, pathlib.Path("."))
        self.assertEqual([
            mock.call(client, pathlib.Path("."), "hopper-active", b"active-baseline", 3.5),
            mock.call(client, pathlib.Path("."), "hopper-reentry", b"reentry-baseline", 3.5),
        ], wait_change.call_args_list)

    def test_bottom_crc_isolates_action_bar(self):
        framebuffer = bytearray(1024)
        expected = hil.bottom_crc(framebuffer)
        framebuffer[128 * 6 + 3] = 1  # y=48, outside the action bar
        self.assertEqual(hil.bottom_crc(framebuffer), expected)
        framebuffer[128 * 7 + 3] = 1  # y=59, inside the action bar
        self.assertNotEqual(hil.bottom_crc(framebuffer), expected)

    def test_wrong_screen_identity_is_rejected(self):
        framebuffer = bytearray(1024)
        expected = hil.title_crc(framebuffer)
        framebuffer[0] = 1
        with self.assertRaisesRegex(AssertionError, "unexpected screen identity"):
            hil.assert_title(framebuffer, expected, "negative case")

    @mock.patch("m1_hil_test.capture", side_effect=[bytes(1024), bytes([1]) * 1024])
    def test_failure_dialog_is_not_a_successful_entry(self, _capture):
        with self.assertRaisesRegex(AssertionError, "entry"):
            hil.exercise_scene(
                None, pathlib.Path("."), "scene", 0, 0, lambda: None, 1.0
            )

    @mock.patch("m1_hil_test.click")
    @mock.patch("m1_hil_test.assert_title")
    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.time.monotonic", return_value=0.0)
    @mock.patch(
        "m1_hil_test.capture",
        side_effect=[b"before", b"active", b"active", b"menu", b"reentry", b"cleanup"],
    )
    def test_active_dwell_recaptures_before_exit(
        self, capture, _monotonic, sleep, assert_title, _click
    ):
        client = mock.MagicMock()
        hil.exercise_scene(
            client, pathlib.Path("."), "scene", 1, 2, lambda: None, 1.0,
            active_dwell_s=17.0,
        )
        sleep.assert_called_once_with(17.0)
        self.assertEqual(capture.call_count, 6)
        self.assertEqual(assert_title.call_count, 5)
        client.info.assert_called_once_with()


class TestRecovery(unittest.TestCase):
    def setUp(self):
        self._menu_ready_patch = mock.patch("m1_hil_test._open_main_menu",
                                            return_value=b"menu")
        self._menu_ready_patch.start()

    def tearDown(self):
        self._menu_ready_patch.stop()

    def test_main_menu_logo_ignores_battery_and_charging_pixels(self):
        frame = bytearray(1024)
        frame[3 * 128] = 1
        changed_status = frame.copy()
        changed_status[:48] = b"\xFF" * 48
        self.assertEqual(wifi_audit._main_menu_logo_crc(bytes(frame)),
                         wifi_audit._main_menu_logo_crc(bytes(changed_status)))
        with mock.patch.object(wifi_audit, "_main_menu_logo_crc",
                               return_value=wifi_audit.MAIN_MENU_LOGO_CRC):
            self.assertTrue(wifi_audit._main_menu_ready(bytes(frame)))
        self.assertFalse(wifi_audit._main_menu_ready(bytes(1024)))
        self.assertFalse(wifi_audit._main_menu_ready(b"short"))

    def test_early_rpc_success_still_waits_for_main_menu(self):
        client = mock.MagicMock()
        home, main = b"home", b"main"
        with (
            mock.patch.object(wifi_audit, "_frame", side_effect=[home, main]),
            mock.patch.object(wifi_audit, "_main_menu_ready", side_effect=[False, True]),
            mock.patch.object(wifi_audit, "_wait_change", return_value=main),
            mock.patch.object(wifi_audit, "_click") as click,
        ):
            result = wifi_audit._open_main_menu(client)
        self.assertEqual(main, result)
        click.assert_called_once_with(client, "ok")

    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.recover_device")
    @mock.patch("m1_hil_test.connect")
    def test_failure_issues_bounded_recovery_reboot(self, connect, recover, _sleep):
        client = mock.MagicMock()
        client.__enter__.return_value = client
        connect.return_value = client

        def fail(_client, _artifacts):
            raise AssertionError("boom")

        case = hil.HilCase("negative", "negative", fail)
        with tempfile.TemporaryDirectory() as directory:
            result = hil.execute_case(case, "COM3", 115200, pathlib.Path(directory))
        self.assertEqual(result["status"], "FAIL")
        self.assertIn("boom", result["detail"])
        recover.assert_called_once_with("COM3", 115200)

    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.recover_device", side_effect=OSError("cleanup failed"))
    @mock.patch("m1_hil_test.connect")
    def test_cleanup_failure_does_not_hide_original_failure(self, connect, _recover, _sleep):
        client = mock.MagicMock()
        client.__enter__.return_value = client
        connect.return_value = client

        def fail(_client, _artifacts):
            raise AssertionError("original failure")

        case = hil.HilCase("negative", "negative", fail)
        with tempfile.TemporaryDirectory() as directory:
            result = hil.execute_case(case, "COM3", 115200, pathlib.Path(directory))
        self.assertEqual(result["status"], "FAIL")
        self.assertIn("original failure", result["detail"])
        self.assertIn("cleanup failed", result["detail"])


    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.recover_device", side_effect=ValueError("invalid CRC"))
    @mock.patch("m1_hil_test.connect")
    def test_value_error_during_recovery_preserves_original_failure(self, connect, _recover, _sleep):
        client = mock.MagicMock()
        client.__enter__.return_value = client
        connect.return_value = client

        def fail(_client, _artifacts):
            raise AssertionError("original failure")

        case = hil.HilCase("negative", "negative", fail)
        with tempfile.TemporaryDirectory() as directory:
            result = hil.execute_case(case, "COM3", 115200, pathlib.Path(directory))
        self.assertEqual(result["status"], "FAIL")
        self.assertIn("original failure", result["detail"])
        self.assertIn("invalid response", result["detail"])
        self.assertNotIn("CRC", result["detail"])

    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.recover_device")
    @mock.patch("m1_hil_test.connect")
    def test_interrupt_finalizes_reports_before_recovery(self, connect, _recover, _sleep):
        client = mock.MagicMock()
        client.__enter__.return_value = client
        connect.return_value = client
        calls = []

        def interrupt(_client, _artifacts):
            raise KeyboardInterrupt

        case = hil.HilCase("interrupt", "interrupt", interrupt)
        with (
            mock.patch.object(hil.m1_resume, "finish",
                              side_effect=lambda _success: calls.append("checkpoint")),
            mock.patch.object(hil.m1_ux_audit, "finish",
                              side_effect=lambda: calls.append("ux")),
            mock.patch.object(hil, "recover_device",
                              side_effect=lambda *_args: calls.append("recovery")),
            tempfile.TemporaryDirectory() as directory,
        ):
            with self.assertRaises(KeyboardInterrupt):
                hil.execute_case(case, "COM3", 115200, pathlib.Path(directory))
        self.assertEqual(["checkpoint", "ux", "recovery"], calls)

    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.recover_device")
    @mock.patch("m1_hil_test.connect")
    def test_recovery_runs_even_when_ux_finalizer_fails(self, connect, recover, _sleep):
        client = mock.MagicMock()
        client.__enter__.return_value = client
        connect.return_value = client

        def fail(_client, _artifacts):
            raise AssertionError("case failed")

        case = hil.HilCase("negative", "negative", fail)
        with (
            mock.patch.object(hil.m1_ux_audit, "finish",
                              side_effect=RuntimeError("finalizer failed")),
            tempfile.TemporaryDirectory() as directory,
        ):
            with self.assertRaisesRegex(RuntimeError, "finalizer failed"):
                hil.execute_case(case, "COM3", 115200, pathlib.Path(directory))
        recover.assert_called_once_with("COM3", 115200)


class TestTransitionBudgets(unittest.TestCase):
    @mock.patch("m1_hil_test.capture", return_value=b"new")
    @mock.patch("m1_hil_test.time.sleep", return_value=None)
    @mock.patch("m1_hil_test.time.monotonic", side_effect=[0.0, 0.0, 2.0])
    def test_capture_after_deadline_is_rejected(self, _monotonic, _sleep, _capture):
        with self.assertRaisesRegex(AssertionError, "after"):
            hil.capture_until_change(None, pathlib.Path("."), "scene", b"old", 1.0)


class TestArtifacts(unittest.TestCase):
    def test_capture_artifacts_retain_only_title_region(self):
        framebuffer = bytes([0xFF]) * 1024
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "capture.png"
            hil.write_redacted_capture(path, framebuffer)
            redacted = path.with_suffix(".fb").read_bytes()
            self.assertTrue(path.exists())
        for x in range(128):
            for y in range(64):
                bit = (redacted[x + (y // 8) * 128] >> (y % 8)) & 1
                self.assertEqual(bit, 1 if y < 10 else 0)

    def test_public_errors_do_not_include_private_paths(self):
        detail = hil.public_error("test", OSError("C:/private/example"))
        self.assertNotIn("private", detail)
        self.assertNotIn("example", detail)


class TestExternalAppValidation(unittest.TestCase):
    def test_rpc_file_read_reassembles_bounded_chunks(self):
        client = driver.M1Hil.__new__(driver.M1Hil)
        client.sequence = 0
        client.port = mock.MagicMock()
        first = struct.pack("<I", 0) + bytes(1024)
        second = struct.pack("<I", 1024) + b"end"
        client._read_frame = mock.MagicMock(side_effect=((0x33, 1, first),
                                                         (0x33, 2, second)))

        result = client.read_file("0:/System/fw_sources.txt")

        self.assertEqual(bytes(1024) + b"end", result)
        self.assertEqual(0x32, client.port.write.call_args.args[0][1])
        self.assertIn(b"0:/System/fw_sources.txt", client.port.write.call_args.args[0])

    def test_rpc_file_write_chunks_and_delete(self):
        client = driver.M1Hil.__new__(driver.M1Hil)
        client.request = mock.MagicMock()
        client.write_file("0:/apps/test.m1app", bytes(range(256)) + b"abc", chunk_size=128)
        client.delete_file("0:/apps/test.m1app")

        calls = client.request.call_args_list
        self.assertEqual(6, len(calls))
        self.assertEqual(0x34, calls[0].args[0])
        self.assertEqual(struct.pack("<I", 259) + b"0:/apps/test.m1app",
                         calls[0].kwargs["payload"])
        for index, expected_offset in enumerate((0, 128, 256), start=1):
            payload = calls[index].kwargs["payload"]
            self.assertEqual(expected_offset, struct.unpack_from("<I", payload)[0])
            self.assertEqual(min(128, 259 - expected_offset), len(payload) - 4)
        self.assertEqual(0x36, calls[4].args[0])
        self.assertEqual(0x37, calls[5].args[0])
        self.assertEqual(b"0:/apps/test.m1app", calls[5].kwargs["payload"])

    def test_external_apps_checks_rpc_before_meshtastic_exit_and_legacy_root(self):
        client = mock.MagicMock()
        events = []
        client.info.side_effect = lambda: events.append("info")
        client.write_file.side_effect = lambda path, data: events.append(("write", path, data))
        client.delete_file.side_effect = lambda path: events.append(("delete", path))

        def title_change(_client, _artifacts, prefix, _root, _timeout):
            if prefix in {"external-category-legacy", "external-return-legacy"}:
                return b"legacy"
            if prefix.startswith("external-category-"):
                return prefix.encode()
            if prefix.startswith("external-return-"):
                return prefix.replace("external-return-", "external-category-").rsplit("-", 1)[0].encode()
            if prefix.startswith("external-can-return-"):
                return b"app"
            return b"root"

        def app_change(_client, _artifacts, prefix, _root, _timeout):
            events.append(prefix)
            return b"app"

        with (
            mock.patch.object(hil, "_reboot_main", return_value=client),
            mock.patch.object(hil, "_open_apps_menu", return_value=True),
            mock.patch.object(hil, "capture", return_value=b"root"),
            mock.patch.object(hil, "capture_until_title_change", side_effect=title_change),
            mock.patch.object(hil, "capture_until_change", side_effect=app_change),
            mock.patch.object(hil, "title_crc", side_effect=lambda frame: frame),
            mock.patch.object(hil, "click", side_effect=lambda _client, button, count=1: events.append(button)),
            mock.patch.object(pathlib.Path, "read_bytes", return_value=b"synthetic-elf"),
        ):
            result = hil.run_external_game_apps(client, pathlib.Path("."))

        meshtastic = events.index("external-app-2-1")
        self.assertEqual(["info", "back"], events[meshtastic + 1:meshtastic + 3])
        for prefix in ("external-can-sniffer", "external-can-sniffer-reentry",
                       "external-can-send", "external-can-saved"):
            self.assertIn(prefix, events)
        self.assertIn(("write", "0:/apps/_hil_legacy.m1app", b"synthetic-elf"), events)
        self.assertIn(("delete", "0:/apps/_hil_legacy.m1app"), events)
        self.assertIn("legacy root", result)
        self.assertIn("RPC remained active", result)

    def test_external_apps_reject_missing_symbol_frame(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "_reboot_main", return_value=client),
            mock.patch.object(hil, "_open_apps_menu", return_value=True),
            mock.patch.object(hil, "capture", return_value=b"root"),
            mock.patch.object(hil, "capture_until_title_change", return_value=b"category"),
            mock.patch.object(hil, "capture_until_change", return_value=b"app"),
            mock.patch.object(hil, "title_crc", side_effect=lambda frame: frame),
            mock.patch.object(hil, "click"),
            mock.patch.object(hil.zlib, "crc32",
                              return_value=hil.EXTERNAL_APP_MISSING_SYMBOL_FRAME_CRC),
        ):
            with self.assertRaisesRegex(AssertionError, "missing symbol"):
                hil.run_external_game_apps(client, pathlib.Path("."))


class TestSubghzCli(unittest.TestCase):
    def test_optional_device_parsers_use_bounded_tokens(self):
        source = (pathlib.Path(__file__).resolve().parents[1] /
                  "Sub_Ghz" / "subghz_cli_parse.c").read_text(encoding="utf-8")
        self.assertNotIn("sscanf(", source)
        self.assertIn("cli_uint32_token", source)
        self.assertIn("device != 0U", source)

    def test_carrier_dispatch_precedes_shorter_rx_prefixes(self):
        source = (pathlib.Path(__file__).resolve().parents[1] /
                  "m1_csrc" / "m1_cli.c").read_text(encoding="utf-8")
        carrier = source.index('strncmp(pcCommandString, "subghz tx_carrier"')
        self.assertLess(carrier, source.index('strncmp(pcCommandString, "subghz rx_raw"'))
        self.assertLess(carrier, source.index('strncmp(pcCommandString, "subghz rx"'))

    def test_subghz_cli_rx_is_continuous_repeatable_and_fixture_free(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz rx\r\n", b"Usage: subghz rx\r\n",
            b"No signal decoded\r\n", b"Princeton: 0x000000000074BADE, 24 bits\r\n"
            b"Packets received 1\r\n")

        result = hil.run_subghz_cli_rx(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"subghz rx 433920000 1", timeout=10),
            mock.call(0x60, {0x61}, b"subghz rx 433920000 0 extra", timeout=10),
            mock.call(0x60, {0x61}, b"subghz rx", timeout=15),
            mock.call(0x60, {0x61}, b"subghz rx 433920000 0", timeout=15),
        ], client.request.call_args_list)
        client.info.assert_called_once_with()
        self.assertIn("no live decode claimed", result)

    def test_subghz_cli_rx_raw_is_continuous_repeatable_and_private(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz rx_raw\r\n", b"No signal captured\r\n",
            b"+400 -1200 Samples received 2\r\n", b"Usage: subghz rx_raw\r\n")

        result = hil.run_subghz_cli_rx_raw(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"subghz rx_raw 433920000 0", timeout=10),
            mock.call(0x60, {0x61}, b"subghz rx_raw", timeout=15),
            mock.call(0x60, {0x61}, b"subghz rx_raw 433920000", timeout=15),
            mock.call(0x60, {0x61}, b"subghz rx_raw 433920000 0", timeout=10),
        ], client.request.call_args_list)
        client.info.assert_not_called()
        self.assertIn("no ambient samples logged", result)

    def test_subghz_cli_carrier_is_continuous_and_opt_in(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz tx_carrier|rx_carrier\r\n",
            b"Usage: subghz tx_carrier|rx_carrier\r\n",
            b"Carrier complete\r\n", b"Carrier complete\r\n")

        result = hil.run_subghz_cli_carrier(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"subghz tx_carrier 299999999", timeout=10),
            mock.call(0x60, {0x61}, b"subghz rx_carrier 433920000 0", timeout=10),
            mock.call(0x60, {0x61}, b"subghz rx_carrier 433920000", timeout=15),
            mock.call(0x60, {0x61}, b"subghz tx_carrier 433920000", timeout=15),
        ], client.request.call_args_list)
        client.info.assert_called_once_with()
        self.assertIn("without off-air reception claims", result)
        self.assertIn("subghz-cli-carrier", hil.OPT_IN_CASE_IDS)
        self.assertNotIn("subghz-cli-carrier", {
            case.test_id for case in hil.select_cases(hil.CASES, None)})

    def test_subghz_cli_chat_tx_etx_and_opt_in(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz chat\r\n", b"TX: 9 bytes\r\nChat complete\r\n",
            b"Typed\r\nTX: 5 bytes\r\nChat complete\r\n")

        result = hil.run_subghz_cli_chat(client, pathlib.Path("."))

        self.assertEqual(3, client.request.call_count)
        self.assertEqual([
            mock.call(b"\x03"), mock.call(b"Typed\r"), mock.call(b"\x03"),
        ], client.port.write.call_args_list)
        client.info.assert_called_once_with()
        self.assertIn("no peer claim", result)
        self.assertIn("subghz-cli-chat", hil.OPT_IN_CASE_IDS)
        self.assertNotIn("subghz-cli-chat", {
            case.test_id for case in hil.select_cases(hil.CASES, None)})

    def test_subghz_cli_encrypt_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Usage: subghz encrypt_keeloq|encrypt_raw\r\n",
            b"Encryption complete\r\n", b"Encryption complete\r\n",
            b"Encryption failed\r\n", b"Usage: subghz encrypt_keeloq|encrypt_raw\r\n")
        client.read_file.return_value = b"M1KL\x01\x20\x00\x00\x00" + bytes(range(16)) + b"ciphertext"

        result = hil.run_subghz_cli_encrypt(client, pathlib.Path("."))

        self.assertEqual(5, client.request.call_count)
        self.assertIn("requested IV", result)
        self.assertEqual(3, client.delete_file.call_count)
        client.info.assert_not_called()

    def test_subghz_cli_encrypt_preserves_reserved_files(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_plain.keys", False)]
        with self.assertRaisesRegex(AssertionError, "reserved"):
            hil.run_subghz_cli_encrypt(client, pathlib.Path("."))
        client.delete_file.assert_not_called()

    def test_subghz_cli_tx_and_cleanup(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz tx\r\n", b"TX complete\r\n",
            b"TX failed: 8\r\n", b"Usage: subghz tx\r\n")
        client.list_files.return_value = [("assets", True)]

        result = hil.run_subghz_cli_tx(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"subghz tx 1 433920000", timeout=10),
            mock.call(0x60, {0x61}, b"subghz tx 74BADE 433920000 403 1 0", timeout=15),
            mock.call(0x60, {0x61}, b"subghz tx 74BADE 433920000 403 255 0", timeout=15),
            mock.call(0x60, {0x61}, b"subghz tx 1 433920000", timeout=10),
        ], client.request.call_args_list)
        self.assertIn("temporary file removed", result)

    def test_subghz_cli_rejects_leftover_fixture(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz tx\r\n", b"TX complete\r\n",
            b"TX failed: 8\r\n")
        client.list_files.return_value = [("_cli_tx.sub", False)]
        with self.assertRaisesRegex(AssertionError, "not removed"):
            hil.run_subghz_cli_tx(client, pathlib.Path("."))

    def test_subghz_cli_tx_file_override_and_cleanup(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: subghz tx_from_file\r\n",
            b"TX complete\r\n", b"TX complete\r\n",
            b"TX complete\r\n")
        client.list_files.side_effect = ([], [("assets", True)])

        result = hil.run_subghz_cli_tx_file(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61},
                      f"subghz tx_from_file {hil.SUBGHZ_TX_FILE_FIXTURE} 0".encode(),
                      timeout=10),
            mock.call(0x60, {0x61},
                      f"subghz tx_from_file {hil.SUBGHZ_TX_FILE_FIXTURE} 1 0".encode(),
                      timeout=15),
            mock.call(0x60, {0x61},
                      f"subghz tx_from_file {hil.SUBGHZ_TX_FILE_FIXTURE} 2 0".encode(),
                      timeout=15),
            mock.call(0x60, {0x61},
                      f"subghz tx_from_file {hil.SUBGHZ_TX_FILE_FIXTURE} 1 0".encode(),
                      timeout=15),
        ], client.request.call_args_list)
        self.assertEqual([
            mock.call(hil.SUBGHZ_TX_FILE_FIXTURE, hil.subghz_tx_file_fixture()),
            mock.call(hil.SUBGHZ_TX_FILE_FIXTURE, hil.subghz_decode_fixture()),
            mock.call(hil.SUBGHZ_TX_FILE_FIXTURE, hil.subghz_native_noise_fixture()),
        ], client.write_file.call_args_list)
        client.delete_file.assert_called_once_with(hil.SUBGHZ_TX_FILE_FIXTURE)
        self.assertIn("native NOISE", result)

    def test_subghz_rpc_tx_cycles_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = [
            hil.RpcNackError(0x91, b"\x03"),
            hil.RpcNackError(0x90, b"\x02"),
            *([b"", hil.RpcNackError(0x90, b"\x03"), b"",
              hil.RpcNackError(0x91, b"\x03"), b""] * 2),
            hil.RpcNackError(0x90, b"\x0D"),
        ]
        with mock.patch.object(hil.time, "sleep"):
            result = hil.run_subghz_rpc_tx(client, pathlib.Path("."))

        self.assertEqual(13, client.request.call_count)
        self.assertEqual(2, client.write_file.call_count)
        self.assertEqual(hil.SUBGHZ_TX_FILE_FIXTURE,
                         client.write_file.call_args_list[0].args[0])
        client.delete_file.assert_called_once_with(hil.SUBGHZ_TX_FILE_FIXTURE)
        client.info.assert_called_once_with()
        self.assertIn("re-entry", result)

    def test_subghz_decode_raw_uses_princeton_fixture_and_cleans_up(self):
        fixture = hil.subghz_decode_fixture()
        data_line = next(line for line in fixture.splitlines() if line.startswith(b"RAW_Data: "))
        self.assertEqual(98, len(data_line.split()) - 1)
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.read_file.return_value = b"subghz_ignore=00000000\n"
        client.request.return_value = b"Princeton: 0x555503, 24 bits, repeat 1\r\n"

        result = hil.run_subghz_decode_raw(client, pathlib.Path("."))

        client.write_file.assert_called_once_with(hil.SUBGHZ_DECODE_FIXTURE, fixture)
        client.delete_file.assert_called_once_with(hil.SUBGHZ_DECODE_FIXTURE)
        self.assertIn("expected protocol and key", result)

    def test_subghz_decode_enables_and_restores_ignored_gates(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.read_file.return_value = b"subghz_ignore=00000008\n"
        client.request.return_value = b"Princeton: 0x000555503, 24 bits, repeat 2\r\n"
        with mock.patch.object(hil, "toggle_subghz_gates_filter",
                               side_effect=lambda current: current) as toggle:
            result = hil.run_subghz_decode_raw(client, pathlib.Path("."))

        self.assertEqual(2, toggle.call_count)
        client.delete_file.assert_called_once_with(hil.SUBGHZ_DECODE_FIXTURE)
        self.assertIn("filter restored", result)

    def test_subghz_decode_restores_ignored_gates_after_failure(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.read_file.return_value = b"subghz_ignore=00000008\n"
        client.request.return_value = b"No protocol decoded (98 samples)\r\n"
        with mock.patch.object(hil, "toggle_subghz_gates_filter",
                               side_effect=lambda current: current) as toggle:
            with self.assertRaisesRegex(AssertionError, "did not decode"):
                hil.run_subghz_decode_raw(client, pathlib.Path("."))

        self.assertEqual(2, toggle.call_count)
        client.delete_file.assert_called_once_with(hil.SUBGHZ_DECODE_FIXTURE)

    def test_subghz_decode_never_deletes_preexisting_fixture(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_decode.sub", False)]
        client.read_file.return_value = b"subghz_ignore=00000000\n"
        with self.assertRaisesRegex(AssertionError, "already exists"):
            hil.run_subghz_decode_raw(client, pathlib.Path("."))
        client.delete_file.assert_not_called()


class TestNfcCli(unittest.TestCase):
    def test_field_detection_is_repeatable(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: nfc field\r\n", b"NFC field: absent\r\n",
            b"NFC field: present\r\n", b"Usage: nfc field\r\n")
        result = hil.run_nfc_cli_field(client, pathlib.Path("."))
        self.assertEqual(4, client.request.call_count)
        self.assertIn("twice", result)


class TestNfcCliScanner(unittest.TestCase):
    def test_no_card_plain_and_tree_reports_recover(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: nfc scanner [-t|--tree]\r\n",
            b"Protocols detected:\r\n",
            b"Protocols detected: \r\n",
            b"Usage: nfc emulate <path>\r\n")

        result = hil.run_nfc_cli_scanner(client, pathlib.Path("."))

        self.assertEqual(4, client.request.call_count)
        self.assertIn("plain/tree", result)
        self.assertIn("nfc-cli-scanner", {case.test_id for case in hil.CASES})

    def test_invalid_scanner_option_fails_the_case(self):
        client = mock.MagicMock()
        client.request.return_value = b"Error: unexpected\r\n"
        with self.assertRaises(AssertionError):
            hil.run_nfc_cli_scanner(client, pathlib.Path("."))
        self.assertEqual(1, client.request.call_count)


class TestNfcCliMfu(unittest.TestCase):
    def test_no_card_read_write_and_recovery(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            *(b"Usage: nfc mfu rdbl -b <block>\r\n" for _ in range(4)),
            *(b'Error: "No card"\r\n' for _ in range(3)),
            b"Usage: nfc emulate <path>\r\n")

        result = hil.run_nfc_cli_mfu(client, pathlib.Path("."))

        self.assertEqual(8, client.request.call_count)
        self.assertIn("no physical read/write", result)
        self.assertIn("nfc-cli-mfu", {case.test_id for case in hil.CASES})

    def test_invalid_mfu_input_stops_before_rf(self):
        client = mock.MagicMock()
        client.request.return_value = b"Error: unexpected\r\n"
        with self.assertRaises(AssertionError):
            hil.run_nfc_cli_mfu(client, pathlib.Path("."))
        self.assertEqual(1, client.request.call_count)


class TestNfcCliRaw(unittest.TestCase):
    def test_no_card_raw_sessions_and_recovery(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            *(b"Usage: nfc raw -p 15\r\n" for _ in range(3)),
            b'Error: "No card"\r\n', b'Error: "No card"\r\n',
            b'Error: "No card"\r\n', b'Error: "No card"\r\n',
            b'Error: "No card"\r\n', b'Error: "No card"\r\n',
            b"Usage: nfc emulate <path>\r\n")

        result = hil.run_nfc_cli_raw(client, pathlib.Path("."))

        self.assertEqual(10, client.request.call_count)
        self.assertIn("NFC-A/B/F/V", result)
        self.assertIn("CRC/select/timeout", result)
        self.assertIn("nfc-cli-raw", {case.test_id for case in hil.CASES})

    def test_invalid_raw_input_stops_before_rf(self):
        client = mock.MagicMock()
        client.request.return_value = b"Error: unexpected\r\n"
        with self.assertRaises(AssertionError):
            hil.run_nfc_cli_raw(client, pathlib.Path("."))
        self.assertEqual(1, client.request.call_count)


class TestNfcCliDump(unittest.TestCase):
    def test_no_card_dump_preserves_files_and_recovers(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            *(b"Usage: nfc dump [-f <path>]\r\n" for _ in range(4)),
            *(b"Error: card not present\r\n" for _ in range(4)),
            b"Usage: nfc emulate <path>\r\n")

        result = hil.run_nfc_cli_dump(client, pathlib.Path("."))

        self.assertEqual(9, client.request.call_count)
        self.assertEqual(2, client.list_files.call_count)
        client.write_file.assert_not_called()
        client.delete_file.assert_not_called()
        self.assertIn("file preservation", result)
        self.assertIn("nfc-cli-dump", {case.test_id for case in hil.CASES})

    def test_preexisting_dump_fixture_is_preserved(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_dump.nfc", False)]
        with self.assertRaises(AssertionError):
            hil.run_nfc_cli_dump(client, pathlib.Path("."))
        client.request.assert_not_called()


class TestNfcCliApdu(unittest.TestCase):
    def test_no_card_sessions_are_bounded_and_repeatable(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            *(b"Usage: nfc apdu [-p 4a|4b|15] -d <hex>\r\n" for _ in range(3)),
            *(b'Error: "No card"\r\n' for _ in range(4)),
            b"Usage: nfc emulate <path>\r\n")

        result = hil.run_nfc_cli_apdu(client, pathlib.Path("."))

        self.assertEqual(8, client.request.call_count)
        self.assertIn("auto/4A/4B/15", result)
        self.assertIn("subsequent RPC passed", result)
        self.assertIn("nfc-cli-apdu", {case.test_id for case in hil.CASES})

    def test_invalid_apdu_input_is_rejected_before_rf(self):
        client = mock.MagicMock()
        client.request.return_value = b"Error: unexpected\r\n"
        with self.assertRaises(AssertionError):
            hil.run_nfc_cli_apdu(client, pathlib.Path("."))
        self.assertEqual(1, client.request.call_count)


class TestNfcCliEmulate(unittest.TestCase):
    def test_saved_card_emulation_is_repeatable(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Usage: nfc emulate [-f] <path>\r\n", b"Usage: nfc emulate [-f] <path>\r\n",
            *(b"Emulation complete\r\n" for _ in range(7)),
            b"Usage: nfc emulate [-f] <path>\r\n")
        result = hil.run_nfc_cli_emulate(client, pathlib.Path("."))
        self.assertEqual(10, client.request.call_count)
        client.delete_file.assert_called_once_with(hil.NFC_RPC_FIXTURE)
        self.assertIn("positional/-f/--file", result)
        self.assertIn("NFC-V", result)
        self.assertIn("SLIX", result)
        self.assertIn("NTAG I2C", result)
        i2c_fixture = client.write_file.call_args_list[3].args[1]
        self.assertIn(b"Mifare version: 00 04 04 05 02 01 13 03", i2c_fixture)
        self.assertIn(b"Pages total: 231", i2c_fixture)
        self.assertIn(b"Page 230: 00 00 00 00\n", i2c_fixture)
        self.assertIn(b"Signature: 00 01", i2c_fixture)
        self.assertIn(b"Counter 2: 65536", i2c_fixture)
        self.assertIn(b"Tearing 1: BD", i2c_fixture)
        self.assertIn(b"Failed authentication attempts: 2", i2c_fixture)
        ntag_fixture = client.write_file.call_args_list[4].args[1]
        self.assertIn(b"Page 41: 40 00 04 04", ntag_fixture)
        self.assertIn(b"Page 42: D8 00 00 00", ntag_fixture)
        self.assertIn(b"Page 43: 01 02 03 04", ntag_fixture)
        self.assertIn(b"Page 44: AB CD 00 00", ntag_fixture)
        self.assertIn(b"Counter 2: 42", ntag_fixture)


class TestNfcRpc(unittest.TestCase):
    def test_saved_card_emulation_reentry_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = [
            hil.RpcNackError(0x9A, b"\x03"),
            *(value for _cycle in range(2) for value in (
                b"", hil.RpcNackError(0x99, b"\x03"),
                b"", hil.RpcNackError(0x9A, b"\x03"),
                b"", hil.RpcNackError(0x9B, b"\x03"))),
            hil.RpcNackError(0x99, b"\x0D"),
        ]

        result = hil.run_nfc_rpc_emulate(client, pathlib.Path("."))

        self.assertEqual(14, client.request.call_count)
        self.assertEqual(3, client.write_file.call_count)
        type4_fixture = client.write_file.call_args_list[1].args[1]
        self.assertIn(b"SAK: 60", type4_fixture)
        self.assertIn(b"ATS: 07 78 80 42 02 AA BB", type4_fixture)
        fixture = client.write_file.call_args_list[0].args[1]
        self.assertIn(b"Device type: ISO14443-3A", fixture)
        self.assertIn(b"UID: 01 02 03 04 05 06 07 08 09 0A", fixture)
        client.delete_file.assert_called_once_with(hil.NFC_RPC_FIXTURE)
        self.assertIn("re-entry passed", result)

    def test_read_response_is_bounded_and_repeatable(self):
        client = mock.MagicMock()
        client.request.side_effect = [
            hil.RpcNackError(0xA0, b"\x02"), bytes(4), bytes(4),
        ]
        result = hil.run_nfc_rpc_read(client, pathlib.Path("."))
        self.assertEqual(3, client.request.call_count)
        self.assertEqual(2, client.request.call_args_list.count(
            mock.call(0xA0, {0xA1}, timeout=10)))
        client.info.assert_called_once_with()
        self.assertIn("no physical card claim", result)
        self.assertIn("nfc-rpc-read", {case.test_id for case in hil.CASES})

    def test_apdu_rejects_bad_input_and_recovers(self):
        client = mock.MagicMock()
        client.request.side_effect = [
            *(hil.RpcNackError(0xA2, b"\x02") for _ in range(3)),
            *(hil.RpcNackError(0xA2, b"\x0C") for _ in range(4)),
            b"",
        ]
        result = hil.run_nfc_rpc_apdu(client, pathlib.Path("."))
        self.assertEqual(8, client.request.call_count)
        self.assertIn("four no-card sessions", result)
        self.assertIn("nfc-rpc-apdu", {case.test_id for case in hil.CASES})


class TestIrCliDecode(unittest.TestCase):
    def test_nec_file_conversion_and_console_decode(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Usage: ir decode <input> [output]\r\n",
            b"File successfully decoded.\r\n",
            b"Protocol: NEC address: 0x0004 command: 0x0008\r\nFile successfully decoded.\r\n",
            b"Usage: ir decode <input> [output]\r\n")
        client.read_file.return_value = (
            b"Filetype: IR signals file\r\nVersion: 1\r\n#\r\nname: SyntheticNEC\r\n"
            b"type: parsed\r\nprotocol: NEC\r\n")

        result = hil.run_ir_cli_decode(client, pathlib.Path("."))

        self.assertEqual(4, client.request.call_count)
        fixture = client.write_file.call_args.args[1]
        self.assertIn(b"name: SyntheticNEC", fixture)
        self.assertIn(b"type: raw", fixture)
        self.assertEqual(2, client.delete_file.call_count)
        self.assertIn("RAW-to-parsed file output", result)
        self.assertIn("ir-cli-decode", {case.test_id for case in hil.CASES})

    def test_decode_preserves_preexisting_fixtures(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_decode_out.ir", False)]
        with self.assertRaises(AssertionError):
            hil.run_ir_cli_decode(client, pathlib.Path("."))
        client.write_file.assert_not_called()
        client.request.assert_not_called()


class TestIrLearnCancel(unittest.TestCase):
    @mock.patch("m1_misc_menu_audit._frame")
    @mock.patch("m1_misc_menu_audit._click")
    @mock.patch("m1_misc_menu_audit._reboot_menu")
    def test_learn_cancel_reentry(self, reboot, click, frame):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        result = hil.run_ir_learn_cancel(client)
        self.assertEqual(2, reboot.call_count)
        self.assertIn("re-entry passed", result)
        self.assertIn("ir-learn-cancel", {case.test_id for case in hil.CASES})


class TestIrDebugRx(unittest.TestCase):
    @mock.patch("m1_misc_menu_audit._frame", return_value=b"debug")
    @mock.patch("m1_misc_menu_audit._click")
    @mock.patch("m1_misc_menu_audit._reboot_menu")
    def test_debug_rx_back_reentry_and_rpc_health(self, reboot, click, frame):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        result = hil.run_ir_debug_rx(client)
        self.assertEqual(2, reboot.call_count)
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "down", 5)))
        self.assertEqual(3, client.info.call_count)
        self.assertIn("re-entry", result)
        self.assertIn("ir-debug-rx", {case.test_id for case in hil.CASES})


class TestIrCustomMove(unittest.TestCase):
    @mock.patch("m1_misc_menu_audit._frame")
    @mock.patch("m1_misc_menu_audit._click")
    @mock.patch("m1_misc_menu_audit._reboot_menu")
    @mock.patch("m1_misc_menu_audit._select_custom_remote")
    def test_move_verifies_first_to_last_order(self, select_named, reboot, click, frame):
        client = mock.MagicMock()
        reboot.side_effect = lambda client, _selection: client
        client.list_files.return_value = []
        client.read_file.return_value = (
            b"Filetype: IR signals file\nVersion: 1\n"
            b"name: Sig1\ntype: parsed\nname: Sig2\ntype: parsed\n"
            b"name: Sig0\ntype: parsed\n")

        result = hil.run_ir_custom_move(client)

        select_named.assert_called_once_with(client, "_hil_move.ir")
        client.delete_file.assert_called_once_with("0:/IR/Custom/_hil_move.ir")
        self.assertIn("first-to-last", result)
        self.assertIn("held Send release", result)
        self.assertIn(mock.call(0x20, {0x06}, payload=b"\x00", timeout=10),
                      client.request.call_args_list)
        self.assertIn(mock.call(0x21, {0x06}, payload=b"\x00", timeout=10),
                      client.request.call_args_list)
        self.assertIn("ir-custom-move", {case.test_id for case in hil.CASES})

    @mock.patch("m1_misc_menu_audit._select_custom_remote")
    def test_move_preserves_preexisting_fixture(self, select_named):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_move.ir", False)]
        with self.assertRaises(AssertionError):
            hil.run_ir_custom_move(client)
        client.write_file.assert_not_called()
        select_named.assert_not_called()


class TestRfidCli(unittest.TestCase):
    def test_typed_raw_read_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Usage: rfid read\r\n", b"Emulation failed or invalid\r\n",
            b"Write failed or invalid\r\n", b"Usage: rfid raw_emulate\r\n",
            b"No card detected\r\n", b"Emulation complete\r\n",
            b"Write complete\r\n", b"Emulation complete\r\n", b"RAW capture failed\r\n",
            b"RAW capture saved\r\n", b"Pulses: 8\r\nProtocol: not found\r\n",
        )

        result = hil.run_rfid_cli(client, pathlib.Path("."))

        self.assertEqual(11, client.request.call_count)
        self.assertEqual(2, client.list_files.call_count)
        self.assertEqual([
            mock.call(hil.RFID_CLI_RAW_FIXTURE),
            mock.call(hil.RFID_CLI_CAPTURE_FIXTURE),
        ], client.delete_file.call_args_list)
        client.info.assert_called_once_with()
        self.assertIn("no physical card claim", result)
        self.assertIn("rfid-cli", {case.test_id for case in hil.CASES})

    def test_preexisting_fixture_is_preserved(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_hil_cli_raw.rfid", False)]
        with self.assertRaises(AssertionError):
            hil.run_rfid_cli(client, pathlib.Path("."))
        client.write_file.assert_not_called()
        client.request.assert_not_called()


class TestRfidRpc(unittest.TestCase):
    def test_saved_key_emulation_reentry_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = [
            hil.RpcNackError(0x94, b"\x03"), hil.RpcNackError(0x96, b"\x03"),
            hil.RpcNackError(0x97, b"\x02"),
            *(value for _cycle in range(2) for value in (
                b"", hil.RpcNackError(0x93, b"\x03"),
                b"", hil.RpcNackError(0x94, b"\x03"),
                b"", hil.RpcNackError(0x95, b"\x03"))),
            b"", b"", b"",
            b"", hil.RpcNackError(0x96, b"\x03"), b"",
            hil.RpcNackError(0x94, b"\x03"), b"",
            hil.RpcNackError(0x93, b"\x0D"), b"\x00", b"\x00",
        ]

        result = hil.run_rfid_rpc_emulate(client, pathlib.Path("."))

        self.assertEqual(26, client.request.call_count)
        self.assertEqual(3, client.write_file.call_count)
        self.assertIn(
            b"Packettype: EM4100", client.write_file.call_args_list[0].args[1])
        client.delete_file.assert_called_once_with(hil.RFID_RPC_FIXTURE)
        self.assertIn("bounded reads passed", result)

    def test_preexisting_fixture_is_preserved(self):
        client = mock.MagicMock()
        client.request.side_effect = [
            hil.RpcNackError(0x94, b"\x03"), hil.RpcNackError(0x96, b"\x03"),
            hil.RpcNackError(0x97, b"\x02")]
        client.list_files.return_value = [("_hil_rpc.rfid", False)]
        with self.assertRaisesRegex(AssertionError, "already exists"):
            hil.run_rfid_rpc_emulate(client, pathlib.Path("."))
        client.delete_file.assert_not_called()


class TestIrCli(unittest.TestCase):
    def test_ir_cli_universal_lists_unique_names_and_cleans_fixture(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Invalid universal name\r\n",
            b"Valid signals:\r\n\tShared\r\n\tOther\r\n",
        )

        result = hil.run_ir_cli_universal(client, pathlib.Path("."))

        client.write_file.assert_called_once()
        self.assertEqual(2, client.write_file.call_args[0][1].count(b"name: Shared"))
        client.delete_file.assert_called_once_with("0:/IR/Universal/tv.ir")
        self.assertIn("each synthetic brand once", result)

    def test_ir_cli_universal_retries_one_lost_listing_response(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("tv.ir", False)]
        client.request.side_effect = (
            b"Invalid universal name\r\n", TimeoutError(),
            b"Valid signals:\r\n\tShared\r\n",
        )

        hil.run_ir_cli_universal(client, pathlib.Path("."))

        self.assertEqual(3, client.request.call_count)

    def test_ir_cli_universal_retries_directory_readiness(self):
        client = mock.MagicMock()
        client.list_files.side_effect = (TimeoutError(), [])
        client.request.side_effect = (
            b"Invalid universal name\r\n",
            b"Valid signals:\r\n\tShared\r\n\tOther\r\n",
        )

        with mock.patch.object(hil.time, "sleep"):
            hil.run_ir_cli_universal(client, pathlib.Path("."))

        self.assertEqual(2, client.list_files.call_count)
        client.make_dir.assert_not_called()

    def test_ir_cli_universal_preserves_existing_asset(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("tv.ir", False)]
        client.request.side_effect = (
            b"Invalid universal name\r\n",
            b"Valid signals:\r\n\tShared\r\n\tOther\r\n",
        )

        hil.run_ir_cli_universal(client, pathlib.Path("."))

        client.read_file.assert_not_called()
        client.write_file.assert_not_called()
        client.delete_file.assert_not_called()

    def test_ir_cli_universal_tx_and_cleanup(self):
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.side_effect = (
            b"Invalid universal name\r\n", b"Transmit completed!\r\n",
        )

        result = hil.run_ir_cli_universal_tx(client, pathlib.Path("."))

        self.assertEqual(2, client.write_file.call_args[0][1].count(b"name: _HIL_"))
        client.delete_file.assert_called_once_with("0:/IR/Universal/tv/_HIL_.ir")
        self.assertIn("two universal brand signals", result)

    def test_ir_cli_universal_tx_preserves_preexisting_fixture(self):
        client = mock.MagicMock()
        client.list_files.return_value = [("_HIL_.ir", False)]
        with self.assertRaisesRegex(AssertionError, "already exists"):
            hil.run_ir_cli_universal_tx(client, pathlib.Path("."))
        client.write_file.assert_not_called()
        client.delete_file.assert_not_called()

    def test_ir_cli_rx_reception_and_cleanup(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Receiving INFRARED...\r\n", b"Receiving INFRARED...\r\n", b"Usage: ir tx\r\n",
        )

        result = hil.run_ir_cli_rx(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"ir rx raw", timeout=15),
            mock.call(0x60, {0x61}, b"ir rx", timeout=15),
            mock.call(0x60, {0x61}, b"ir rx invalid", timeout=10),
        ], client.request.call_args_list)
        self.assertEqual(2, client.port.write.call_count)
        client.port.write.assert_called_with(b"\x03")
        self.assertIn("without an external fixture", result)

    def test_ir_cli_tx_covers_new_and_legacy_commands(self):
        client = mock.MagicMock()
        client.request.side_effect = (
            b"Usage: ir tx <protocol> <address> <command> (hex)\r\n",
            b"Transmit completed!\r\n",
            b"Transmit completed!\r\n",
            b"Transmit completed!\r\n",
            b"Transmit completed!\r\n",
            b"Usage: ir tx <protocol> <address> <command> (hex)\r\n",
        )

        result = hil.run_ir_cli_tx(client, pathlib.Path("."))

        raw_512 = b"ir tx RAW F:38000 DC:33 " + b" ".join(
            str(index % 8 + 1).encode("ascii") for index in range(512)
        )
        self.assertGreater(len(raw_512), 64)
        self.assertEqual([
            mock.call(0x60, {0x61}, b"ir tx NEC 1", timeout=10),
            mock.call(0x60, {0x61}, b"ir tx NEC 07 02", timeout=10),
            mock.call(0x60, {0x61}, b"ir tx RAW F:38000 DC:33 9000 4500 560 560", timeout=10),
            mock.call(0x60, {0x61}, raw_512, timeout=10),
            mock.call(0x60, {0x61}, b"mtest 40 2 7 2 0", timeout=10),
            mock.call(0x60, {0x61}, b"ir tx NEC 1", timeout=10),
        ], client.request.call_args_list)
        self.assertIn("CLI RPC remained responsive", result)

    def test_ir_cli_tx_rejects_failure(self):
        client = mock.MagicMock()
        client.request.return_value = b"Transmit failed or cancelled!\r\n"
        with self.assertRaisesRegex(AssertionError, "not rejected"):
            hil.run_ir_cli_tx(client, pathlib.Path("."))

        client.request.side_effect = (
            b"Usage: ir tx\r\n", b"Transmit failed or cancelled!\r\n")
        with self.assertRaisesRegex(AssertionError, "transmission or cleanup failed"):
            hil.run_ir_cli_tx(client, pathlib.Path("."))

    def test_ir_raw_fixture_and_repeated_tx_cleanup(self):
        fixture = hil.ir_raw_fixture()
        data_line = next(line for line in fixture.splitlines() if line.startswith(b"data: "))
        self.assertEqual(512, len(data_line.split()) - 1)
        client = mock.MagicMock()
        client.list_files.return_value = []
        client.request.return_value = b"Usage: ir tx\r\n"
        with (
            mock.patch.object(hil, "_reboot_menu", return_value=client),
            mock.patch.object(hil, "select_browser_item", side_effect=(b"one", b"two")),
            mock.patch.object(hil, "_title_crc", side_effect=(11, 22, 33)),
            mock.patch.object(hil, "_wait_change", return_value=b"sending"),
            mock.patch.object(hil, "_wait_title") as wait_title,
            mock.patch.object(hil.time, "sleep"),
        ):
            result = hil.run_ir_raw_tx(client, pathlib.Path("."))

        client.write_file.assert_called_once_with(hil.IR_RAW_FIXTURE, fixture)
        client.delete_file.assert_called_once_with(hil.IR_RAW_FIXTURE)
        self.assertIn("hold-to-repeat", result)
        self.assertEqual(2, wait_title.call_count)
        self.assertIn(mock.call(0x20, {0x06}, payload=b"\x00", timeout=10),
                      client.request.call_args_list)
        self.assertIn(mock.call(0x21, {0x06}, payload=b"\x00", timeout=10),
                      client.request.call_args_list)


class TestSdUpdateCancellation(unittest.TestCase):
    def test_file_list_parser(self):
        client = driver.M1Hil.__new__(driver.M1Hil)
        client.request = mock.MagicMock(return_value=(
            b"0:/\0"
            + b"\x01" + struct.pack("<IHH", 0, 0, 0) + b"fixtures\0"
            + b"\x00" + struct.pack("<IHH", 16, 0, 0) + b"image.bin\0"
        ))
        self.assertEqual([("fixtures", True), ("image.bin", False)],
                         client.list_files())
        client.request.assert_called_once_with(
            0x30, {0x31}, payload=b"0:/", timeout=15)

    def test_validated_synthetic_fixtures(self):
        stm32_path, stm32_image = hil.sd_update_fixtures(False)[0]
        self.assertTrue(stm32_path.endswith(".bin"))
        self.assertEqual(driver.FW_CONFIG_MAGIC[0],
                         struct.unpack_from("<I", stm32_image, driver.FW_CONFIG_OFFSET)[0])
        self.assertEqual(struct.unpack("<I", stm32_image[-4:])[0],
                         hil.stm32_crc32(stm32_image[:-4]))

        esp32_image, esp32_md5 = hil.sd_update_fixtures(True)
        self.assertEqual(0, len(esp32_image[1]) % 4)
        self.assertEqual(32, len(esp32_md5[1]))
        self.assertEqual(esp32_md5[1], esp32_md5[1].upper())
        self.assertNotIn(b"\n", esp32_md5[1])

    def test_cancel_dialog_requires_default_cancel_and_flash_controls(self):
        frame = bytearray(1024)

        def set_pixel(x, y):
            frame[x + (y // 8) * 128] |= 1 << (y % 8)

        self.assertFalse(hil.flash_cancel_dialog_visible(frame))
        for x in range(30, 45):
            for y in range(53, 55):
                set_pixel(x, y)
        self.assertFalse(hil.flash_cancel_dialog_visible(frame))
        set_pixel(80, 58)
        self.assertTrue(hil.flash_cancel_dialog_visible(frame))

    def test_esp32_stub_decode_uses_safe_cli_self_test(self):
        client = mock.MagicMock()
        client.request.return_value = b"ESP32 stub LZ4: PASS\r\n"

        result = hil.run_esp32_stub_decode(client, pathlib.Path("."))

        client.request.assert_called_once_with(
            0x60, {0x61}, b"mtest 73 0", timeout=10)
        client.info.assert_called_once_with()
        self.assertIn("without ESP32 flashing", result)

        client.request.return_value = b"ESP32 stub LZ4: FAIL\r\n"
        with self.assertRaisesRegex(AssertionError, "self-test failed"):
            hil.run_esp32_stub_decode(client, pathlib.Path("."))

    def test_esp32_stub_upload_executes_stub_and_recovers_native_rpc(self):
        client = mock.MagicMock()
        client.request.side_effect = (b"ESP32 stub upload: PASS\r\n", b"\x01")

        result = hil.run_esp32_stub_upload(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(0x60, {0x61}, b"mtest 74 0", timeout=45),
            mock.call(0x50, {0x51}, b"\x01", timeout=40),
        ], client.request.call_args_list)
        client.info.assert_called_once_with()
        self.assertIn("without flashing", result)

        client.request.reset_mock()
        client.request.side_effect = None
        client.request.return_value = b"ESP32 stub upload: FAIL\r\n"
        with self.assertRaisesRegex(AssertionError, "upload or flash-size query failed"):
            hil.run_esp32_stub_upload(client, pathlib.Path("."))
        client.request.assert_called_once_with(
            0x60, {0x61}, b"mtest 74 0", timeout=45)

    def test_ota_list_wait_retries_transient_rpc_timeout(self):
        client = mock.MagicMock()
        with (
            mock.patch.object(hil, "_frame", side_effect=(TimeoutError(), b"release")),
            mock.patch.object(hil, "_title_crc", side_effect=(1, 2)),
            mock.patch.object(hil, "browser_selected_top", return_value=12),
            mock.patch.object(hil.time, "sleep"),
        ):
            self.assertEqual(b"release", hil._wait_ota_list(client, b"source", 1.0))

    def test_ota_catalog_source_indices_follow_migrated_identities(self):
        client = mock.MagicMock()
        client.read_file.return_value = (
            b"# Source: comments do not define entries\n"
            b"Source: C3 Brain\nOwner: third-party\nRepo: brain\nCategory: esp32\n"
            b"Source: Other\nOwner: third-party\nRepo: other\nCategory: esp32\n"
            b"Source: Preferred\nOwner: hapaxx11\nRepo: m1-esp32-brain\nCategory: esp32\n"
            b"Source: Alternative\nOwner: sincere360\nRepo: M1_SiN360_ESP32\nCategory: esp32\n"
            b"Source: Firmware\nOwner: hapaxx11\nRepo: M1\n"
        )
        self.assertEqual((3, 0), hil.ota_catalog_source_indices(client, True))

        client.read_file.return_value = (
            b"Source: Official\nOwner: third-party\nRepo: official\nCategory: firmware\n"
            b"Source: Hapax\nOwner: hapaxx11\nRepo: M1\nCategory: firmware\n"
            b"Source: C3\nOwner: third-party\nRepo: M1\nCategory: firmware\n"
            b"Source: SiN360\nOwner: sincere360\nRepo: M1_SiN360\nCategory: firmware\n"
        )
        self.assertEqual((3, 1), hil.ota_catalog_source_indices(client, False))

    def test_ota_catalog_cases_cancel_before_download(self):
        for esp32 in (False, True):
            with self.subTest(esp32=esp32):
                client = mock.MagicMock()
                client.read_file.return_value = b"Max_releases: 10\r\n"
                with (
                    mock.patch.object(hil, "_reboot_settings", return_value=client),
                    mock.patch.object(hil, "_frame", return_value=b"settings"),
                    mock.patch.object(hil, "_wait_change", return_value=b"update"),
                    mock.patch.object(hil, "_wait_ota_list",
                                      side_effect=(b"sources", b"releases-1", b"releases-2")) as wait_list,
                    mock.patch.object(hil, "_wait_title", return_value=b"sources"),
                    mock.patch.object(hil, "_title_crc", side_effect=(10, 20)),
                    mock.patch.object(hil, "ota_catalog_source_indices",
                                      return_value=(2, 0) if esp32 else (3, 1)),
                    mock.patch.object(hil, "write_redacted_capture"),
                    mock.patch.object(hil, "_click") as click,
                ):
                    result = hil.run_ota_catalog(client, pathlib.Path("."), esp32)

                indices = (2, 0) if esp32 else (3, 1)
                expected = [
                    mock.call(client, "down", 5 if esp32 else 4),
                    mock.call(client, "ok"),
                    mock.call(client, "down", 3),
                    mock.call(client, "ok"),
                ]
                for index in indices:
                    expected.extend((mock.call(client, "down", index),
                                     mock.call(client, "ok"),
                                     mock.call(client, "back")))
                expected.append(mock.call(client, "back"))
                self.assertEqual(expected, click.call_args_list)
                self.assertEqual([20.0, 120.0, 120.0],
                                 [call.args[2] for call in wait_list.call_args_list])
                self.assertIn("cancelled before download", result)
                client.info.assert_called_once_with()
                self.assertEqual(mock.call("0:/System/fw_sources.txt", b"Max_releases: 1\r\n"),
                                 client.write_file.call_args_list[0])
                self.assertEqual(mock.call("0:/System/fw_sources.txt", b"Max_releases: 10\r\n"),
                                 client.write_file.call_args_list[-1])
                client.close.assert_called_once_with()

    @mock.patch("m1_hil_test.connect")
    @mock.patch("m1_hil_test._run_ota_catalog_once")
    def test_ota_catalog_retries_once_with_a_fresh_connection(self, run_once, reconnect):
        client = mock.MagicMock()
        client.port.port = "TEST"
        client.port.baudrate = 115200
        run_once.side_effect = (AssertionError("transient"), "passed")
        self.assertEqual("passed", hil.run_ota_catalog(client, pathlib.Path("."), False))
        self.assertEqual(2, run_once.call_count)
        reconnect.assert_called_once_with("TEST", 115200, timeout=20)

    def test_cases_select_fixture_then_back_without_flash(self):
        for esp32 in (False, True):
            with self.subTest(esp32=esp32):
                initial = mock.MagicMock()
                client = mock.MagicMock()
                initial.list_files.return_value = []
                client.list_files.side_effect = lambda path: (
                    [(hil.sd_update_directory(esp32).rsplit("/", 1)[1], True)]
                    if path == "0:/" else [(hil.SD_UPDATE_NAME, False)]
                )
                with (
                    mock.patch.object(hil, "_reboot_settings", return_value=client),
                    mock.patch.object(hil, "_frame", return_value=b"settings"),
                    mock.patch.object(hil, "_wait_change", return_value=b"update"),
                    mock.patch.object(hil, "wait_flash_confirmation", return_value=b"confirm"),
                    mock.patch.object(hil, "_wait_title"),
                    mock.patch.object(hil, "_title_crc", return_value=42),
                    mock.patch.object(hil, "flash_cancel_dialog_visible", return_value=True),
                    mock.patch.object(hil, "browser_selected_top", return_value=0),
                    mock.patch.object(hil, "write_redacted_capture"),
                    mock.patch.object(hil, "_click") as click,
                ):
                    result = hil.run_sd_update_cancel(initial, pathlib.Path("."), esp32)

                self.assertIn("BACK cancelled", result)
                self.assertIn(mock.call(client, "down", 5 if esp32 else 4),
                              click.call_args_list)
                self.assertEqual(2, click.call_args_list.count(mock.call(client, "down")))
                self.assertEqual(mock.call(client, "back"), click.call_args_list[-1])
                self.assertNotIn(mock.call(client, "right"), click.call_args_list)
                client.info.assert_called_once_with()
                client.close.assert_called_once_with()
                initial.make_dir.assert_called_once_with(hil.sd_update_directory(esp32))
                expected_paths = [path for path, _data in hil.sd_update_fixtures(esp32)]
                self.assertEqual([mock.call(path) for path in expected_paths],
                                 client.delete_file.call_args_list)

    def test_multipage_selection_allows_bottom_row_scrolling(self):
        client = mock.MagicMock()
        client.list_files.return_value = (
            [("directory", True)]
            + [(f"file-{index:02}.bin", False) for index in range(8)]
            + [("target.bin", False)]
        )
        positions = [12, 12]
        for next_top in (20, 28, 36, 44, 52, 52, 52, 52, 52, 52):
            positions.extend((positions[-1], next_top))

        with (
            mock.patch.object(hil, "_frame", return_value=b"initial"),
            mock.patch.object(hil, "_wait_change",
                              side_effect=lambda _client, previous, _timeout: previous + b"x"),
            mock.patch.object(hil, "browser_selected_top", side_effect=positions),
            mock.patch.object(hil, "wait_flash_confirmation", return_value=b"confirm") as wait,
            mock.patch.object(hil, "_click") as click,
        ):
            result = hil.select_browser_entry(client, "0:/Firmware", "target.bin")

        self.assertEqual(b"confirm", result)
        self.assertEqual(10, click.call_args_list.count(mock.call(client, "down")))
        click.assert_has_calls([mock.call(client, "ok")])
        wait.assert_called_once_with(client, 10.0)

    def test_new_cases_are_registered(self):
        ids = {case.test_id for case in hil.CASES}
        self.assertIn("stm32-sd-update-cancel", ids)
        self.assertIn("esp32-sd-update-cancel", ids)


class TestStaging(unittest.TestCase):
    def test_write_bytes_sync_flushes_file_contents(self):
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory) / "image.bin"
            with mock.patch("m1_hil.os.fsync") as fsync:
                driver.write_bytes_sync(path, b"firmware")
            self.assertEqual(path.read_bytes(), b"firmware")
            fsync.assert_called_once()

    def test_stage_ejects_volume_before_remount(self):
        events = []
        client = mock.MagicMock()
        client.__enter__.return_value = client
        with tempfile.TemporaryDirectory() as directory:
            image = pathlib.Path(directory) / "input.bin"
            image.write_bytes(b"firmware")
            args = argparse.Namespace(
                image=image,
                name="app.bin",
                drive=pathlib.Path(directory),
                port="COM3",
                baud=115200,
            )
            with (
                mock.patch("m1_hil.M1Hil", return_value=client),
                mock.patch("m1_hil.eject_volume", side_effect=lambda _drive: events.append("eject")),
                mock.patch("m1_hil.connect", side_effect=lambda *_args, **_kwargs: events.append("mount") or client),
            ):
                driver.stage_esp32(args)
        self.assertEqual(events, ["eject", "mount"])


class TestFirmwareFlashing(unittest.TestCase):
    @staticmethod
    def image(version=(0, 8, 0, 164)):
        data = bytearray(0xFFC40)
        struct.pack_into("<I", data, driver.FW_CONFIG_OFFSET, driver.FW_CONFIG_MAGIC[0])
        struct.pack_into("<I", data, driver.FW_CONFIG_OFFSET + 16, driver.FW_CONFIG_MAGIC[1])
        major, minor, build, rc = version
        data[driver.FW_CONFIG_OFFSET + 4:driver.FW_CONFIG_OFFSET + 8] = bytes(
            (rc, build, minor, major)
        )
        return data

    def test_c3_and_hapax_crc_extensions_are_decoded(self):
        c3 = self.image()
        struct.pack_into("<I", c3, driver.FW_CONFIG_OFFSET + 20, driver.FW_CRC2_MAGIC)
        struct.pack_into("<II", c3, driver.FW_CONFIG_OFFSET + 24, 0xFFC00, 0x12345678)
        self.assertEqual((0xFFC00, 0x12345678), driver.firmware_crc_extension(c3))

        hapax = self.image((0, 9, 9, 0))
        struct.pack_into("<I", hapax, driver.FW_CONFIG_OFFSET + 24, driver.FW_CRC2_MAGIC)
        struct.pack_into("<II", hapax, driver.FW_CONFIG_OFFSET + 28, 0xFFC00, 0x89ABCDEF)
        self.assertEqual((0xFFC00, 0x89ABCDEF), driver.firmware_crc_extension(hapax))
        self.assertEqual(b"\x00\x09\x09\x00", driver.firmware_version(hapax))

    def test_inactive_c3_bank_must_report_matching_verified_crc(self):
        image = self.image()
        struct.pack_into("<I", image, driver.FW_CONFIG_OFFSET + 20, driver.FW_CRC2_MAGIC)
        struct.pack_into("<II", image, driver.FW_CONFIG_OFFSET + 24, 0xFFC00, 0x12345678)
        response = bytearray(2 + 2 * driver.FW_BANK_INFO_SIZE)
        struct.pack_into("<H", response, 0, driver.FW_BANK1_ACTIVE)
        inactive = 2 + driver.FW_BANK_INFO_SIZE
        response[inactive + 4] = 1
        struct.pack_into("<II", response, inactive + 5, 0x12345678, 0xFFC00)
        client = mock.MagicMock()
        client.request.return_value = bytes(response)

        driver.verify_inactive_bank_crc(client, image)
        response[inactive + 4] = 0
        client.request.return_value = bytes(response)
        with self.assertRaisesRegex(AssertionError, "inactive bank CRC"):
            driver.verify_inactive_bank_crc(client, image)

    def test_c3_case_verifies_boot_and_restores_hapax(self):
        c3 = self.image()
        struct.pack_into("<I", c3, driver.FW_CONFIG_OFFSET + 20, driver.FW_CRC2_MAGIC)
        struct.pack_into("<II", c3, driver.FW_CONFIG_OFFSET + 24, 0xFFC00, 0x12345678)
        hapax = self.image((0, 9, 9, 0))
        with tempfile.TemporaryDirectory() as directory:
            c3_path = pathlib.Path(directory) / "c3.bin"
            hapax_path = pathlib.Path(directory) / "hapax.bin"
            c3_path.write_bytes(c3)
            hapax_path.write_bytes(hapax)
            client = mock.MagicMock()
            with (
                mock.patch.dict(hil.os.environ, {
                    "M1_C3_FIRMWARE": str(c3_path),
                    "M1_HAPAX_FIRMWARE": str(hapax_path),
                }),
                mock.patch.object(hil, "flash_host") as flash,
                mock.patch.object(hil, "reconnect_after_bank_swap") as reconnect,
                mock.patch.object(hil, "assert_active_firmware") as assert_active,
            ):
                detail = hil.run_c3_firmware_flash(client, pathlib.Path("."))

        self.assertEqual([
            mock.call(client, c3_path, verify_crc_extension=True),
            mock.call(client, hapax_path),
        ], flash.call_args_list)
        self.assertEqual(2, reconnect.call_count)
        self.assertEqual(2, assert_active.call_count)
        self.assertIn("Hapax firmware restored", detail)

    def test_reboot_and_reconnect_establishes_a_clean_rpc_session(self):
        client = mock.MagicMock()
        with mock.patch.object(hil, "reconnect_after_bank_swap") as reconnect:
            hil.reboot_and_reconnect(client)
        client.request.assert_called_once_with(0x05, timeout=5)
        reconnect.assert_called_once_with(client)

    def test_c3_case_restores_hapax_after_injected_c3_failure(self):
        c3 = self.image()
        struct.pack_into("<I", c3, driver.FW_CONFIG_OFFSET + 20, driver.FW_CRC2_MAGIC)
        struct.pack_into("<II", c3, driver.FW_CONFIG_OFFSET + 24, 0xFFC00, 0x12345678)
        hapax = self.image((0, 9, 9, 0))
        with tempfile.TemporaryDirectory() as directory:
            c3_path = pathlib.Path(directory) / "c3.bin"
            hapax_path = pathlib.Path(directory) / "hapax.bin"
            c3_path.write_bytes(c3)
            hapax_path.write_bytes(hapax)
            client = mock.MagicMock()
            with (
                mock.patch.dict(hil.os.environ, {
                    "M1_C3_FIRMWARE": str(c3_path),
                    "M1_HAPAX_FIRMWARE": str(hapax_path),
                }),
                mock.patch.object(hil, "flash_host", side_effect=[AssertionError("injected"), None]) as flash,
                mock.patch.object(hil, "reboot_and_reconnect") as reboot,
                mock.patch.object(hil, "reconnect_after_bank_swap"),
                mock.patch.object(hil, "assert_active_firmware"),
            ):
                with self.assertRaisesRegex(AssertionError, "injected"):
                    hil.run_c3_firmware_flash(client, pathlib.Path("."))
        self.assertEqual(2, flash.call_count)
        self.assertEqual(hapax_path, flash.call_args_list[-1].args[1])
        reboot.assert_called_once_with(client)
        client.info.assert_not_called()

    def test_c3_case_skips_when_fixtures_are_absent(self):
        with mock.patch.dict(hil.os.environ, {"M1_C3_FIRMWARE": "", "M1_HAPAX_FIRMWARE": ""}):
            with self.assertRaisesRegex(driver.HILSkip, "fixtures are required"):
                hil.run_c3_firmware_flash(mock.MagicMock(), pathlib.Path("."))


class TestPrReporting(unittest.TestCase):
    def test_only_pass_is_checked(self):
        results = [
            {"id": "pass-case", "status": "PASS", "detail": "entry 10 ms"},
            {"id": "fail-case", "status": "FAIL", "detail": "timeout"},
            {"id": "skip-case", "status": "SKIP", "detail": "connect: unavailable"},
        ]
        rendered = hil.render_pr_results(results)
        self.assertIn("- [x] `pass-case` — PASS — entry 10 ms", rendered)
        self.assertIn("- [ ] `fail-case` — FAIL — timeout", rendered)
        self.assertIn("- [ ] `skip-case` — SKIP — connect: unavailable", rendered)

    def test_marked_block_is_replaced_and_other_content_is_preserved(self):
        original = (
            "## Description\nKeep this text.\n"
            f"{hil.RESULT_START}\n- [ ] old\n{hil.RESULT_END}\n"
            "## Checklist\nKeep this too.\n"
        )
        updated = hil.update_pr_body(
            original, [{"id": "wifi-airtime", "status": "PASS", "detail": "ok"}]
        )
        self.assertIn("Keep this text.", updated)
        self.assertIn("Keep this too.", updated)
        self.assertIn("- [x] `wifi-airtime` — PASS — ok", updated)
        self.assertNotIn("- [ ] old", updated)
        self.assertEqual(updated.count(hil.RESULT_START), 1)
        self.assertEqual(updated.count(hil.RESULT_END), 1)

    def test_selected_result_preserves_unexecuted_cases(self):
        original = (
            f"{hil.RESULT_START}\n"
            "- [ ] `wifi-airtime` — SKIP\n"
            "- [ ] `wifi-peer-link` — SKIP\n"
            "- [ ] `ble-signal-finder` — SKIP\n"
            f"{hil.RESULT_END}"
        )
        updated = hil.update_pr_body(
            original, [{"id": "wifi-airtime", "status": "PASS", "detail": "ok"}]
        )
        self.assertIn("- [x] `wifi-airtime` — PASS — ok", updated)
        self.assertIn("- [ ] `wifi-peer-link` — SKIP", updated)
        self.assertIn("- [ ] `ble-signal-finder` — SKIP", updated)

    def test_missing_markers_append_nonblocking_hil_section(self):
        updated = hil.update_pr_body(
            "Existing PR body\n",
            [{"id": "wifi-peer-link", "status": "SKIP", "detail": "no hardware"}],
        )
        self.assertTrue(updated.startswith("Existing PR body\n\n## Single-device HIL"))
        self.assertIn("never a merge blocker", updated)
        self.assertIn("--test <case-id> --update-pr", updated)
        self.assertIn("only when specifically requested or recommended", updated)
        self.assertIn("- [ ] `wifi-peer-link` — SKIP — no hardware", updated)

    def test_reports_include_json_and_pr_markdown(self):
        results = [{"id": "ble-signal-finder", "status": "PASS", "detail": "ok"}]
        with tempfile.TemporaryDirectory() as directory:
            markdown, report = hil.write_reports(pathlib.Path(directory), results)
            self.assertIn("- [x] `ble-signal-finder`", markdown.read_text())
            self.assertIn('"status": "PASS"', report.read_text())

    @mock.patch("m1_hil_test.connect", side_effect=OSError("hardware unavailable"))
    def test_missing_hardware_is_a_skip_not_a_failure(self, _connect):
        with tempfile.TemporaryDirectory() as directory:
            result = hil.execute_case(hil.CASES[0], "COM3", 115200, pathlib.Path(directory))
        self.assertEqual(result["status"], "SKIP")
        self.assertIn("connection or I/O error", result["detail"])

    @mock.patch("m1_hil_test.subprocess.run")
    def test_publish_results_uses_gh_and_preserves_body(self, run):
        edited = []

        def fake_gh(command, check, **kwargs):
            self.assertTrue(check)
            if "--jq" in command:
                return subprocess.CompletedProcess(command, 0, stdout="Existing body")
            edited.append(pathlib.Path(command[-1].removeprefix("body=@")).read_text(encoding="utf-8"))
            return subprocess.CompletedProcess(command, 0, stdout="")

        run.side_effect = fake_gh
        hil.publish_results(42, [{"id": "wifi-airtime", "status": "PASS", "detail": "ok"}])
        self.assertEqual(
            run.call_args_list[0].args[0][:3],
            ["gh", "api", "repos/{owner}/{repo}/pulls/42"],
        )
        self.assertEqual(run.call_args_list[1].args[0][:4], ["gh", "api", "--method", "PATCH"])
        self.assertEqual(len(edited), 1)
        self.assertIn("Existing body", edited[0])
        self.assertIn("- [x] `wifi-airtime` — PASS — ok", edited[0])


if __name__ == "__main__":
    unittest.main()
