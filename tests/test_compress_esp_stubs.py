# See COPYING.txt for license details.

import unittest

from scripts.compress_esp_stubs import compress_block, decompress_block, format_bytes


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
