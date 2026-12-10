#!/usr/bin/env python3
"""Host tests for the Text Scroll HIL helper; no hardware is accessed."""

import pathlib
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
import m1_text_scroll_audit as audit  # noqa: E402


class TestTextScrollAudit(unittest.TestCase):
    def test_selected_row_masks_all_other_rows(self):
        frame = b"\xff" * 1024
        row = audit._selected_row(frame)
        self.assertEqual(b"\0" * (6 * 128), row[:6 * 128])
        self.assertEqual(b"\xf0" * 128, row[6 * 128:7 * 128])
        self.assertEqual(b"\xff" * 128, row[7 * 128:])

    def test_selected_row_rejects_invalid_frame(self):
        with self.assertRaisesRegex(AssertionError, "framebuffer"):
            audit._selected_row(b"short")

    def test_suffix_requires_multiple_animation_frames(self):
        expected = b"expected" * 128
        with mock.patch.object(audit, "OMEGA_SUFFIX_ROW_CRCS", (audit._selected_row_crc(expected),)):
            client = mock.MagicMock()
            client.request.side_effect = [b"a" * 1024, b"b" * 1024,
                                          b"c" * 1024, expected]
            with mock.patch.object(audit.time, "sleep", return_value=None):
                self.assertEqual(4, audit._wait_for_suffix(client))

    def test_suffix_requires_animation_not_a_static_match(self):
        expected = b"expected" * 128
        with mock.patch.object(audit, "OMEGA_SUFFIX_ROW_CRCS", (audit._selected_row_crc(expected),)):
            client = mock.MagicMock()
            client.request.return_value = expected
            with self.assertRaisesRegex(AssertionError, "changing animation"):
                audit._wait_for_suffix(client)

    def test_missing_suffix_fails_bounded_wait(self):
        with (
            mock.patch.object(audit, "OMEGA_SUFFIX_ROW_CRCS", (0,)),
            mock.patch.object(audit.time, "monotonic", side_effect=[0.0, 46.0]),
        ):
            client = mock.MagicMock()
            client.request.return_value = b"x" * 1024
            with self.assertRaisesRegex(AssertionError, "expected suffix"):
                audit._wait_for_suffix(client)

    def test_persistence_checks_changed_value_and_restores_original(self):
        original = b"original" * 128
        changed = b"modified" * 128
        client = mock.MagicMock()
        with (
            mock.patch.object(audit, "_open_lcd_row",
                              side_effect=[original, changed, original]),
            mock.patch.object(audit, "_wait_change", side_effect=[changed, original]),
            mock.patch.object(audit, "_reboot_settings", return_value=client),
            mock.patch.object(audit, "_click") as click,
        ):
            result = audit._verify_persistence(client, audit._selected_row_crc(original))
        self.assertIs(result, client)
        click.assert_any_call(client, "right")
        click.assert_any_call(client, "left")
        self.assertEqual(2, click.call_args_list.count(mock.call(client, "back")))

    def test_persistence_rejects_missing_reboot_value(self):
        original = b"original" * 128
        changed = b"modified" * 128
        client = mock.MagicMock()
        with (
            mock.patch.object(audit, "_open_lcd_row", side_effect=[original, original]),
            mock.patch.object(audit, "_wait_change", return_value=changed),
            mock.patch.object(audit, "_reboot_settings", return_value=client),
            mock.patch.object(audit, "_click"),
        ):
            with self.assertRaisesRegex(AssertionError, "survive reboot"):
                audit._verify_persistence(client, audit._selected_row_crc(original))

    def test_text_size_cycles_to_target_and_backs_out(self):
        medium = b"medium!!" * 128
        small = b"small!!!" * 128
        client = mock.MagicMock()
        with (
            mock.patch.object(audit, "_reboot_settings", return_value=client),
            mock.patch.object(audit, "_open_lcd_row", return_value=medium),
            mock.patch.object(audit, "_wait_change", return_value=small),
            mock.patch.object(audit, "_click") as click,
        ):
            result = audit._set_text_size(client, audit._selected_row_crc(small))
        self.assertIs(result, client)
        click.assert_has_calls([mock.call(client, "right"), mock.call(client, "back")])

    def test_failed_animation_deletes_fixture_and_restores_preference(self):
        original = b"original" * 128
        client = mock.MagicMock()
        with (
            mock.patch.object(audit, "_reboot_settings", return_value=client),
            mock.patch.object(audit, "_open_lcd_row", return_value=original),
            mock.patch.object(audit, "_verify_animation",
                              side_effect=AssertionError("missing suffix")),
            mock.patch.object(audit, "_delete_fixture") as delete,
            mock.patch.object(audit, "_restore_preference", return_value=client) as restore,
            mock.patch.object(audit, "_set_text_size", return_value=client) as set_size,
            mock.patch.object(audit, "_click"),
        ):
            with self.assertRaisesRegex(AssertionError, "missing suffix"):
                audit.run(client)
        delete.assert_called_once_with(client)
        restore.assert_called_once_with(client, audit._selected_row_crc(original))
        self.assertEqual(audit.SMALL_TEXT_SIZE_ROW_CRC, set_size.call_args_list[0].args[1])
        self.assertEqual(audit._selected_row_crc(original), set_size.call_args_list[1].args[1])


if __name__ == "__main__":
    unittest.main()
