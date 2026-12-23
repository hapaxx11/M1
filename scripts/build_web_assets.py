#!/usr/bin/env python3
"""Build the release ZIP containing installable SD-card assets and source notices."""

import argparse
import hashlib
from pathlib import Path
import struct
import zipfile


SOURCE_NAMES = {
    "copying",
    "license",
    "license.txt",
    "readme.md",
    "readme.txt",
    "third_party_notices.md",
}

APP_CATEGORY_NAMES = {
    "games": "Games",
    "media": "Media",
    "meshtastic": "GPIO",
    "tools": "Tools",
    "can": "GPIO",
}


def _validate_m1app(path):
    data = Path(path).read_bytes()
    if len(data) < 52 or data[:4] != b"\x7fELF" or data[4:6] != b"\x01\x01":
        raise ValueError(f"invalid external app ELF: {path}")
    header = struct.unpack_from("<16sHHIIIIIHHHHHH", data)
    if header[1] != 1 or header[2] != 40:
        raise ValueError(f"external app is not 32-bit little-endian ARM: {path}")
    section_offset = header[6]
    section_count = header[12]
    string_index = header[13]
    if section_count == 0 or string_index >= section_count:
        raise ValueError(f"invalid external app sections: {path}")
    sections = [struct.unpack_from("<IIIIIIIIII", data, section_offset + i * 40)
                for i in range(section_count)]
    string_section = sections[string_index]
    string_start = string_section[4]
    string_data = data[string_start:string_start + string_section[5]]
    sections_by_name = {}
    for section in sections:
        name_start = section[0]
        name_end = string_data.find(b"\0", name_start)
        if name_start >= len(string_data) or name_end < 0:
            raise ValueError(f"invalid external app section name: {path}")
        name = string_data[name_start:name_end].decode("ascii")
        sections_by_name[name] = section
    for name in (".text", ".m1meta"):
        if name not in sections_by_name:
            raise ValueError(f"external app is missing {name}: {path}")
    if sections_by_name[".text"][5] == 0:
        raise ValueError(f"external app has empty .text: {path}")
    if sections_by_name[".m1meta"][5] < 40:
        raise ValueError(f"external app has an invalid manifest: {path}")


def _asset_files(repository_root, apps_dir):
    root = Path(repository_root)
    app_root = Path(apps_dir)
    files = []

    ir_root = root / "ir_database"
    files.extend(
        (path, f"IR/{path.relative_to(ir_root).as_posix()}")
        for path in ir_root.rglob("*.ir")
        if path.is_file()
    )

    subghz_root = root / "subghz_database"
    files.extend(
        (path, f"SubGHz/{path.relative_to(subghz_root).as_posix()}")
        for path in subghz_root.rglob("*.sub")
        if path.is_file()
    )
    models_db = subghz_root / "models_db" / "models.txt"
    if not models_db.is_file():
        raise ValueError(f"required Sub-GHz models database is missing: {models_db}")
    files.append((models_db, "SubGHz/models_db/models.txt"))

    playlist_root = root / "subghz_playlist"
    files.extend(
        (path, f"SubGHz/playlist/{path.relative_to(playlist_root).as_posix()}")
        for path in playlist_root.rglob("*.txt")
        if path.is_file()
    )

    app_files = sorted(path for path in app_root.rglob("*.m1app") if path.is_file())
    if not app_files:
        raise ValueError(f"no external apps found under {app_root}")
    app_names = set()
    for path in app_files:
        if path.name in app_names:
            raise ValueError(f"external apps must have unique filenames: {path.name}")
        _validate_m1app(path)
        category = APP_CATEGORY_NAMES.get(path.parent.name)
        if category is None:
            raise ValueError(f"external app has no category folder: {path.parent}")
        app_names.add(path.name)
        files.append((path, f"apps/{category}/{path.name}"))

    source_files = [
        (root / "COPYING.txt", "SOURCES/COPYING.txt"),
        (ir_root / "README.txt", "SOURCES/ir_database/README.txt"),
        (ir_root / "SOURCES.md", "SOURCES/ir_database/SOURCES.md"),
        (subghz_root / "README.md", "SOURCES/subghz_database/README.md"),
        (subghz_root / "SOURCES.md", "SOURCES/subghz_database/SOURCES.md"),
        (subghz_root / "LICENSE", "SOURCES/subghz_database/LICENSE"),
        (playlist_root / "SOURCES.md", "SOURCES/subghz_playlist/SOURCES.md"),
        (playlist_root / "LICENSE", "SOURCES/subghz_playlist/LICENSE"),
    ]
    for app_file in app_files:
        app_source = root / "apps" / app_file.relative_to(app_root).parent
        if not app_source.is_dir():
            raise ValueError(f"source directory for external app is missing: {app_source}")
        for path in sorted(app_source.rglob("*")):
            if path.is_file() and path.name.lower() in SOURCE_NAMES:
                relative = path.relative_to(root / "apps").as_posix()
                source_files.append((path, f"SOURCES/apps/{relative}"))

    for path, _archive_name in source_files:
        if not path.is_file():
            raise ValueError(f"required source notice is missing: {path}")
    unique_source_files = {}
    for path, archive_name in source_files:
        unique_source_files[archive_name] = (path, archive_name)
    files.extend(unique_source_files.values())
    return files


def build_web_assets(repository_root, apps_dir, output):
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    files = _asset_files(repository_root, apps_dir)
    names = set()
    install_count = 0

    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for source, archive_name in sorted(files, key=lambda item: item[1]):
            if archive_name in names:
                raise ValueError(f"duplicate archive path: {archive_name}")
            names.add(archive_name)
            if archive_name.startswith(("IR/", "SubGHz/", "apps/")):
                install_count += 1
            info = zipfile.ZipInfo(archive_name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, Path(source).read_bytes())

    data = output.read_bytes()
    result = {
        "fileCount": install_count,
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }
    print(f"Built {output}: {install_count} installable files, {len(data)} bytes")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository-root", type=Path, default=Path.cwd())
    parser.add_argument("--apps-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    build_web_assets(args.repository_root, args.apps_dir, args.output)


if __name__ == "__main__":
    main()
