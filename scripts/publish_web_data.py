#!/usr/bin/env python3
"""Publish repository SD-card data as integrity-checked Web Updater bundles."""

import argparse
import hashlib
import json
from pathlib import Path
import struct


BUNDLE_MAGIC = b"M1PK"
BUNDLE_VERSION = 1
HEADER_SIZE = 9


def _safe_destination(path, root):
    normalized = path.replace("\\", "/")
    parts = normalized.split("/")
    if (
        not normalized.startswith(f"{root}/")
        or any(part in {"", ".", ".."} for part in parts)
        or ":" in normalized
        or len(normalized.encode("utf-8")) > 250
    ):
        raise ValueError(f"unsafe SD-card destination: {path!r}")
    return normalized


def _package_files(repository_root, package_id):
    root = Path(repository_root)
    if package_id == "ir":
        source_root = root / "ir_database"
        files = (
            (path, f"IR/{path.relative_to(source_root).as_posix()}")
            for path in source_root.rglob("*.ir")
            if path.is_file()
        )
    elif package_id == "subghz":
        database_root = root / "subghz_database"
        playlist_root = root / "subghz_playlist"
        files = (
            [
                (path, f"SubGHz/{path.relative_to(database_root).as_posix()}")
                for path in database_root.rglob("*.sub")
                if path.is_file()
            ]
            + [
                (database_root / "models_db" / "models.txt",
                 "SubGHz/models_db/models.txt")
            ]
            + [
                (path, f"SubGHz/playlist/{path.relative_to(playlist_root).as_posix()}")
                for path in playlist_root.rglob("*.txt")
                if path.is_file()
            ]
        )
    else:
        raise ValueError(f"unknown data package: {package_id!r}")

    return sorted(files, key=lambda item: item[1])


def build_bundle(package_id, files):
    roots = {"ir": "IR", "subghz": "SubGHz"}
    if package_id not in roots:
        raise ValueError(f"unknown data package: {package_id!r}")
    root = roots[package_id]
    payload = bytearray()
    entries = []
    seen_paths = set()

    for source, destination in sorted(files, key=lambda item: item[1]):
        destination = _safe_destination(destination, root)
        if destination in seen_paths:
            raise ValueError(f"duplicate SD-card destination: {destination!r}")
        seen_paths.add(destination)
        data = Path(source).read_bytes()
        entries.append({
            "path": destination,
            "offset": len(payload),
            "size": len(data),
        })
        payload.extend(data)

    if not entries:
        raise ValueError(f"{package_id} package has no source files")

    manifest = json.dumps(
        {"format": BUNDLE_VERSION, "files": entries},
        ensure_ascii=False,
        separators=(",", ":"),
        sort_keys=True,
    ).encode("utf-8")
    bundle = (
        BUNDLE_MAGIC
        + struct.pack("<BI", BUNDLE_VERSION, len(manifest))
        + manifest
        + payload
    )
    return bundle, len(entries)


def publish_data_packages(repository_root, output_dir):
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    packages = {}

    specs = (
        ("ir", "ir-database.m1pack", "Infrared remote database"),
        ("subghz", "subghz-data.m1pack", "Sub-GHz signals, playlists, and Proto Pirate Models DB"),
    )
    for package_id, filename, name in specs:
        bundle, file_count = build_bundle(
            package_id, _package_files(repository_root, package_id)
        )
        (output_dir / filename).write_bytes(bundle)
        packages[package_id] = {
            "name": name,
            "fileCount": file_count,
            "size": len(bundle),
            "sha256": hashlib.sha256(bundle).hexdigest(),
            "downloadUrl": f"data/{filename}",
        }

    manifest = {"version": BUNDLE_VERSION, "packages": packages}
    (output_dir / "packages.json").write_text(
        json.dumps(manifest, indent=2) + "\n",
        encoding="utf-8",
    )
    print(
        "Published Web Updater data packages: "
        + ", ".join(f"{key} ({value['fileCount']} files)" for key, value in packages.items())
    )
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository-root", type=Path, default=Path.cwd())
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    publish_data_packages(args.repository_root, args.output)


if __name__ == "__main__":
    main()
