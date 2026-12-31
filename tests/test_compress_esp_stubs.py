# See COPYING.txt for license details.

import unittest

from scripts.compress_esp_stubs import (
    C6_SEGMENT_COUNT,
    EXPECTED_SEGMENT_COUNT,
    compress_block,
    compress_source,
    decompress_block,
    format_bytes,
    select_c6_source,
)


class EspStubCompressionTests(unittest.TestCase):
    def test_round_trip_representative_payloads(self):
        payloads = (
            b"",
            b"literal data",
            bytes(16384),
            b"abcd" * 4096 + b"trailer",
            bytes((index * 37 + index // 7) & 0xFF for index in range(8192)),
        )
        for payload in payloads:
            with self.subTest(size=len(payload)):
                compressed = compress_block(payload)
                self.assertEqual(compressed, compress_block(payload))
                self.assertEqual(payload, decompress_block(compressed))

    def test_format_bytes_separates_c_array_rows(self):
        rendered = format_bytes(bytes(range(17)))
        self.assertIn("0xf,\n", rendered)
        self.assertTrue(rendered.endswith("0x10"))
        self.assertNotIn(",,", rendered)

    def test_source_rewrite_rejects_skipped_segment_pair(self):
        segment = ".addr = 1074266112, .size = 4, .data = (const uint8_t[]){1, 2, 3, 4}"
        source = "\n".join([segment] * EXPECTED_SEGMENT_COUNT)
        _result, checksums, original, stored = compress_source(source)
        self.assertEqual(EXPECTED_SEGMENT_COUNT, len(checksums))
        self.assertEqual(EXPECTED_SEGMENT_COUNT * 4, original)
        self.assertLessEqual(stored, original)

        skipped_pair = source.replace(
            ".addr = 1074266112", ".addr = 0x40000000", 2)
        with self.assertRaisesRegex(ValueError, "expected 14.*found 12"):
            compress_source(skipped_pair)

    def test_c6_selection_discards_other_target_payloads(self):
        c6_segment = ".addr = 1082130432, .size = 4, .data = (const uint8_t[]){1, 2, 3, 4}"
        other_segment = ".addr = 1074266112, .size = 4, .data = (const uint8_t[]){5, 6, 7, 8}"
        source = (
            "const esp_stub_t esp_stub[ESP_MAX_CHIP] = {\n"
            "    {},\n"
            "    // esp32.json\n"
            f"    {{{other_segment}}},\n"
            "    // esp32c6.json\n"
            f"    {{{c6_segment},\n{c6_segment}}},\n"
            "    {},\n};\n"
        )

        selected = select_c6_source(source)
        _result, checksums, original, stored = compress_source(selected, C6_SEGMENT_COUNT)

        self.assertNotIn("5, 6, 7, 8", selected)
        self.assertEqual(2, selected.count(".addr ="))
        self.assertEqual(C6_SEGMENT_COUNT, len(checksums))
        self.assertEqual(C6_SEGMENT_COUNT * 4, original)
        self.assertLessEqual(stored, original)

    def test_c6_selection_rejects_unknown_table_layout(self):
        with self.assertRaisesRegex(ValueError, "unrecognised ESP stub table"):
            select_c6_source("const esp_stub_t esp_stub[ESP_MAX_CHIP] = {};\n")

    def test_decoder_rejects_truncated_and_overrunning_blocks(self):
        malformed = (
            b"",
            b"\x50abc",
            b"\xf0",
            b"\x10a\x01",
            b"\x10a\x00\x00",
            b"\x10a\x02\x00",
            b"\x4fa\x01\x00",
        )
        for compressed in malformed:
            with self.subTest(compressed=compressed):
                with self.assertRaises(ValueError):
                    decompress_block(compressed, output_limit=8)


if __name__ == "__main__":
    unittest.main()
