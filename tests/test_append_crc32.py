import contextlib
import io
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools.append_crc32 import main, write_ihex


FLASH_BASE = 0x08000000


def decode_ihex(text):
    memory = {}
    upper = 0
    ended = False
    for line in text.splitlines():
        assert line.startswith(":")
        record = bytes.fromhex(line[1:])
        assert len(record) == record[0] + 5
        assert sum(record) & 0xFF == 0
        count, offset, kind = record[0], int.from_bytes(record[1:3], "big"), record[3]
        data = record[4:4 + count]
        if kind == 0:
            assert not ended
            address = upper + offset
            assert address + count <= (upper | 0xFFFF) + 1
            for index, value in enumerate(data):
                memory[address + index] = value
        elif kind == 4:
            assert count == 2 and offset == 0
            upper = int.from_bytes(data, "big") << 16
        elif kind == 1:
            assert count == 0 and offset == 0
            ended = True
        else:
            raise AssertionError(f"unexpected record type {kind}")
    assert ended
    start = min(memory)
    end = max(memory) + 1
    return start, bytes(memory[address] for address in range(start, end))


class AppendCrc32Test(unittest.TestCase):
    def test_ihex_round_trip_preserves_data_and_crosses_64k_boundary(self):
        data = bytes(range(256)) * 257
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "firmware.hex"
            write_ihex(output, data, FLASH_BASE)
            address, decoded = decode_ihex(output.read_text(encoding="ascii"))
        self.assertEqual(FLASH_BASE, address)
        self.assertEqual(data, decoded)

    def test_cli_hex_matches_final_crc_enabled_binary(self):
        raw = bytearray(b"\xFF" * 0xFFC40)
        struct.pack_into("<I", raw, 0, 0x20000000)
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "firmware.bin"
            binary = Path(directory) / "firmware_wCRC.bin"
            hexadecimal = Path(directory) / "firmware.hex"
            source.write_bytes(raw)
            arguments = [
                "append_crc32.py", str(source), "--output", str(binary),
                "--hapax-revision", "1", "--hex-output", str(hexadecimal),
            ]
            with mock.patch.object(sys, "argv", arguments), contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(0, main())
            address, decoded = decode_ihex(hexadecimal.read_text(encoding="ascii"))
            expected = binary.read_bytes()
        self.assertEqual(FLASH_BASE, address)
        self.assertEqual(expected, decoded)
        self.assertLessEqual(len(expected), 0x100000)
        self.assertNotEqual(raw, expected)


if __name__ == "__main__":
    unittest.main()
