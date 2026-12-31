#!/usr/bin/env python3
# See COPYING.txt for license details.

import argparse
import re
import zlib
from pathlib import Path

SEGMENT = re.compile(
    r"(?P<prefix>\.addr\s*=\s*\d+\s*,\s*\.size\s*=\s*)(?P<size>\d+)"
    r"(?P<data>\s*,\s*\.data\s*=\s*\(const uint8_t\[\]\)\s*\{)(?P<bytes>.*?)\}",
    re.DOTALL,
)
EXPECTED_SEGMENT_COUNT = 14
C6_SEGMENT_COUNT = 2
FIRST_NON_C6_TARGET = "    // esp32.json\n"
C6_TARGET = "    // esp32c6.json\n"


def select_c6_source(text: str) -> str:
    first = text.find(FIRST_NON_C6_TARGET)
    c6 = text.find(C6_TARGET)
    if first < 0 or c6 < first:
        raise ValueError("unrecognised ESP stub table layout")
    empty = "    { .header = {0}, .segments = {{0}} },\n"
    placeholders = (
        "    // Unsupported on M1: ESP32, S2, C3, S3, C2, C5 and H2.\n"
        + empty * 7 + "\n"
    )
    selected = text[:first] + placeholders + text[c6:]
    return selected.replace("    {},\n", empty)


def _length(out: bytearray, length: int) -> None:
    while length >= 255:
        out.append(255)
        length -= 255
    out.append(length)


def compress_block(data: bytes) -> bytes:
    out = bytearray()
    positions = {}
    anchor = 0
    index = 0
    match_limit = max(0, len(data) - 8)

    while index < match_limit:
        key = data[index:index + 4]
        previous = positions.get(key)
        positions[key] = index
        if previous is None or index - previous > 65535:
            index += 1
            continue

        match = 0
        while (index + match < match_limit and
               data[previous + match] == data[index + match]):
            match += 1
        if match < 4:
            index += 1
            continue

        literal_len = index - anchor
        token_pos = len(out)
        out.append(min(literal_len, 15) << 4)
        if literal_len >= 15:
            _length(out, literal_len - 15)
        out.extend(data[anchor:index])
        out.extend((index - previous).to_bytes(2, "little"))
        match_len = match - 4
        out[token_pos] |= min(match_len, 15)
        if match_len >= 15:
            _length(out, match_len - 15)
        index += match
        anchor = index

    literal_len = len(data) - anchor
    out.append(min(literal_len, 15) << 4)
    if literal_len >= 15:
        _length(out, literal_len - 15)
    out.extend(data[anchor:])
    return bytes(out)


def decompress_block(data: bytes, output_size: int | None = None,
                     output_limit: int | None = None) -> bytes:
    if not data:
        raise ValueError("empty LZ4 block")

    out = bytearray()
    index = 0

    def check_output(additional: int) -> None:
        size = len(out) + additional
        if output_size is not None and size > output_size:
            raise ValueError("LZ4 output exceeds expected size")
        if output_limit is not None and size > output_limit:
            raise ValueError("LZ4 output exceeds limit")

    while index < len(data):
        token = data[index]
        index += 1
        literal_length = token >> 4
        if literal_length == 15:
            while True:
                if index >= len(data):
                    raise ValueError("truncated literal length")
                byte = data[index]
                index += 1
                literal_length += byte
                if byte != 255:
                    break
        if literal_length > len(data) - index:
            raise ValueError("truncated literals")
        check_output(literal_length)
        out.extend(data[index:index + literal_length])
        index += literal_length
        if index == len(data):
            break
        if len(data) - index < 2:
            raise ValueError("truncated match offset")

        offset = data[index] | data[index + 1] << 8
        index += 2
        if offset == 0 or offset > len(out):
            raise ValueError("invalid match offset")
        match_length = token & 15
        if match_length == 15:
            while True:
                if index >= len(data):
                    raise ValueError("truncated match length")
                byte = data[index]
                index += 1
                match_length += byte
                if byte != 255:
                    break
        match_length += 4
        check_output(match_length)
        for _ in range(match_length):
            out.append(out[-offset])

    if output_size is not None and len(out) != output_size:
        raise ValueError("LZ4 output size mismatch")
    return bytes(out)


def format_bytes(data: bytes) -> str:
    return ",\n".join(
        "                    " + ", ".join(f"0x{byte:x}" for byte in data[offset:offset + 16])
        for offset in range(0, len(data), 16)
    )


def format_checksums(checksums: list[int]) -> str:
    rows = ["    " + ", ".join(f"0x{crc:08x}U" for crc in checksums[index:index + 4]) + ","
            for index in range(0, len(checksums), 4)]
    return (
        "/* See COPYING.txt for license details. */\n"
        "/* Generated from the nonempty, uncompressed ESP32 ROM-stub payloads. */\n\n"
        "#pragma once\n\n#include <stdint.h>\n\n"
        "static const uint32_t esp_stub_expected_crc32[] = {\n"
        + "\n".join(rows) + "\n};\n"
    )


def compress_source(
        text: str, expected_segment_count: int = EXPECTED_SEGMENT_COUNT
) -> tuple[str, list[int], int, int]:
    if ".stored_size" in text:
        raise ValueError("input already contains compressed segments; use the uncompressed upstream source")

    original_total = 0
    stored_total = 0
    checksums = []

    def replace(match: re.Match) -> str:
        nonlocal original_total, stored_total
        original = bytes(int(token, 0) for token in re.findall(r"0x[0-9a-fA-F]+|\d+", match.group("bytes")))
        if len(original) != int(match.group("size")):
            raise ValueError("segment size does not match payload")
        compressed = compress_block(original)
        if decompress_block(compressed, output_size=len(original)) != original:
            raise ValueError("compressed segment failed its round-trip check")
        stored = compressed if len(compressed) < len(original) else original
        checksums.append(zlib.crc32(original) & 0xFFFFFFFF)
        original_total += len(original)
        stored_total += len(stored)
        return (
            match.group("prefix") + str(len(original)) + ",\n"
            + f"                .stored_size = {len(stored) if stored is compressed else 0}"
            + match.group("data") + "\n" + format_bytes(stored) + "}"
        )

    result = SEGMENT.sub(replace, text)
    if len(checksums) != expected_segment_count:
        raise ValueError(f"expected {expected_segment_count} nonempty ESP stub segments, found {len(checksums)}")
    return result, checksums, original_total, stored_total


def main() -> int:
    parser = argparse.ArgumentParser(description="Retain and LZ4-compress the M1 ESP32-C6 ROM stub segments")
    parser.add_argument("input", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--checksum-output", type=Path)
    args = parser.parse_args()

    result, checksums, original_total, stored_total = compress_source(
        select_c6_source(args.input.read_text(encoding="utf-8")), C6_SEGMENT_COUNT)
    print(f"Original payload: {original_total} bytes")
    print(f"Stored payload: {stored_total} bytes")
    print(f"Saved: {original_total - stored_total} bytes ({100 * (original_total - stored_total) / original_total:.1f}%)")
    if args.output:
        args.output.write_text(result, encoding="utf-8")
    if args.checksum_output:
        args.checksum_output.write_text(format_checksums(checksums), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
