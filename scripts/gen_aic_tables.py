#!/usr/bin/env python3
"""Extract Momentum's AIC substitution and access-code tables into one asset."""

import argparse
from pathlib import Path
import re

TABLES = (
    ("s_box", 9 * 256),
    ("access_code_table_1", 5 * 10 * 100),
    ("access_code_table_2", 10 * 10),
)


def extract_array(source, name, expected_size):
    match = re.search(rf"static const uint8_t {name}(?:\[\d+\])+ = \{{", source)
    if not match:
        raise ValueError(f"missing AIC table: {name}")
    end = source.find("};", match.end())
    if end < 0:
        raise ValueError(f"unterminated AIC table: {name}")
    values = bytes(
        int(token, 0)
        for token in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", source[match.end():end])
    )
    if len(values) != expected_size:
        raise ValueError(f"invalid {name} size: {len(values)} != {expected_size}")
    return values


def generate(source_path, output_path):
    source = Path(source_path).read_text(encoding="utf-8")
    data = b"".join(extract_array(source, name, size) for name, size in TABLES)
    output_path = Path(output_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_bytes(data)
    return len(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    print(f"Generated {args.output}: {generate(args.source, args.output)} bytes")


if __name__ == "__main__":
    main()
