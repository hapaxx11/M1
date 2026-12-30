#!/usr/bin/env python3
"""Tests for the release SD-card asset archive builder."""

import hashlib
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build_web_assets as builder


def make_app(text_size=4, manifest_size=40):
    strings = b"\0.text\0.m1meta\0.shstrtab\0"
    text_offset = 52
    manifest_offset = text_offset + text_size
    strings_offset = manifest_offset + manifest_size
    sections_offset = strings_offset + len(strings)
    header = struct.pack(
        "<16sHHIIIIIHHHHHH", b"\x7fELF\x01\x01" + bytes(10), 1, 40, 1, 0, 0,
        sections_offset, 0, 52, 0, 0, 40, 4, 3,
    )
    sections = [
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 6, 0, text_offset, text_size, 0, 0, 4, 0),
        (7, 1, 3, 0, manifest_offset, manifest_size, 0, 0, 4, 0),
        (16, 3, 0, 0, strings_offset, len(strings), 0, 0, 1, 0),
    ]
    return (header + bytes(text_size) + bytes(manifest_size) + strings +
            b"".join(struct.pack("<IIIIIIIIII", *section) for section in sections))


class TestBuildWebAssets(unittest.TestCase):
    def create_sources(self, root):
        files = {
            "COPYING.txt": "project license",
            "ir_database/TV/sample.ir": "ir remote",
            "ir_database/TV/Universal_Power.ir": "Filetype: IR signals file\nVersion: 1\n\n#\nname: Shared\ntype: parsed\nprotocol: NEC\naddress: 01 00 00 00\ncommand: 02 00 00 00\n",
            "ir_database/TV/Universal_Vol_up.ir": "Filetype: IR signals file\nVersion: 1\n\n#\nname: Shared\ntype: parsed\nprotocol: NEC\naddress: 01 00 00 00\ncommand: 03 00 00 00\n\n#\nname: Other\ntype: parsed\nprotocol: NEC\naddress: 01 00 00 00\ncommand: 03 00 00 00\n",
            "ir_database/TV/Universal_Vol_dn.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/TV/Universal_Mute.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/TV/Universal_Ch_next.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/TV/Universal_Ch_prev.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/Audio/Universal_Power.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/Projector/Universal_Projector.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/Fan/Universal_Fan.ir": "Filetype: IR signals file\nVersion: 1\n",
            "ir_database/README.txt": "IR usage",
            "ir_database/SOURCES.md": "IR provenance",
            "subghz_database/Doorbells/sample.sub": "signal",
            "subghz_database/models_db/models.txt": "models",
            "subghz_database/README.md": "Sub-GHz usage",
            "subghz_database/SOURCES.md": "Sub-GHz provenance",
            "subghz_database/LICENSE": "Sub-GHz license",
            "NFC/assets/mf_ultralight_c_dict.nfc": "00112233445566778899AABBCCDDEEFF",
            "NFC/assets/skylanders.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n0001: Sonic Boom\n",
            "NFC/assets/sz_id.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n9421: MOSKOV.VOKZ.\n",
            "NFC/assets/charlie_gates.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n6766: Davis\n",
            "NFC/assets/clipper_agencies.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n0004: BART\n",
            "NFC/assets/clipper_zones.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n0004:0001: Colma\n",
            "NFC/assets/sk_id.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n9421: MOSKOV.VOKZ.\n",
            "NFC/assets/sev_id.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n9421: MOSKOV.VOKZ.\n",
            "NFC/assets/charlie_types.nfc": "Filetype: Flipper NFC resources\nVersion: 1\n367: Adult\n",
            "NFC/assets/aic_tables.bin": bytes(7404),
            "NFC/assets/SOURCES.md": "NFC provenance",
            "subghz_playlist/Fans/list.txt": "playlist",
            "subghz_playlist/SOURCES.md": "playlist provenance",
            "subghz_playlist/LICENSE": "playlist license",
            "apps/meshtastic/README.md": "app usage",
            "apps/meshtastic/LICENSE": "app license",
            "apps/meshtastic/THIRD_PARTY_NOTICES.md": "app provenance",
            "apps/meshtastic/lib/nanopb/LICENSE.txt": "nanopb license",
            "apps/tools/future/README.md": "future app usage",
            "apps/games/README.md": "game app usage",
            "apps/media/README.md": "media app usage",
            "apps/can/README.md": "CAN app usage",
            "apps/can/LICENSE": "CAN app license",
            "apps/can/THIRD_PARTY_NOTICES.md": "CAN app provenance",
            "build/apps/meshtastic/m1-meshtastic.m1app": make_app(),
            "build/apps/tools/future.m1app": make_app(),
            "build/apps/games/snake.m1app": make_app(),
            "build/apps/games/tetris.m1app": make_app(),
            "build/apps/media/music_player.m1app": make_app(),
            "build/apps/can/can_bus.m1app": make_app(),
        }
        for name, content in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            if isinstance(content, bytes):
                path.write_bytes(content)
            else:
                path.write_text(content, encoding="utf-8")
        return files

    def test_builds_current_assets_and_upstream_notices_into_one_zip(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            sources = self.create_sources(root)
            output = root / "release" / "m1-assets.zip"

            first = builder.build_web_assets(root, root / "build" / "apps", output)
            first_bytes = output.read_bytes()
            second = builder.build_web_assets(root, root / "build" / "apps", output)

            self.assertEqual(first, second)
            self.assertEqual(first["size"], len(first_bytes))
            self.assertEqual(first["sha256"], hashlib.sha256(first_bytes).hexdigest())
            self.assertEqual(first["fileCount"], 33)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertTrue(
                    all(info.compress_type == zipfile.ZIP_DEFLATED for info in archive.infolist())
                )
                self.assertEqual(
                    names,
                    {
                        "IR/TV/sample.ir",
                        "IR/TV/Universal_Power.ir",
                        "IR/TV/Universal_Vol_up.ir",
                        "IR/TV/Universal_Vol_dn.ir",
                        "IR/TV/Universal_Mute.ir",
                        "IR/TV/Universal_Ch_next.ir",
                        "IR/TV/Universal_Ch_prev.ir",
                        "IR/Audio/Universal_Power.ir",
                        "IR/Projector/Universal_Projector.ir",
                        "IR/Fan/Universal_Fan.ir",
                        "IR/Universal/tv.ir",
                        "IR/Universal/audio.ir",
                        "IR/Universal/projector.ir",
                        "IR/Universal/fan.ir",
                        "IR/Universal/tv/Shared.ir",
                        "IR/Universal/tv/Other.ir",
                        "SubGHz/models_db/models.txt",
                        "NFC/system/mf_ultralight_c_dict.nfc",
                        "NFC/assets/skylanders.nfc",
                        "NFC/assets/sz_id.nfc",
                        "NFC/assets/charlie_gates.nfc",
                        "NFC/assets/clipper_agencies.nfc",
                        "NFC/assets/clipper_zones.nfc",
                        "NFC/assets/sk_id.nfc",
                        "NFC/assets/sev_id.nfc",
                        "NFC/assets/charlie_types.nfc",
                        "NFC/assets/aic_tables.bin",
                        "apps/GPIO/m1-meshtastic.m1app",
                        "apps/GPIO/can_bus.m1app",
                        "apps/Tools/future.m1app",
                        "apps/Games/snake.m1app",
                        "apps/Games/tetris.m1app",
                        "apps/Media/music_player.m1app",
                        "SOURCES/COPYING.txt",
                        "SOURCES/ir_database/README.txt",
                        "SOURCES/ir_database/SOURCES.md",
                        "SOURCES/subghz_database/README.md",
                        "SOURCES/subghz_database/SOURCES.md",
                        "SOURCES/subghz_database/LICENSE",
                        "SOURCES/nfc_assets/SOURCES.md",
                        "SOURCES/apps/meshtastic/README.md",
                        "SOURCES/apps/meshtastic/LICENSE",
                        "SOURCES/apps/meshtastic/THIRD_PARTY_NOTICES.md",
                        "SOURCES/apps/meshtastic/lib/nanopb/LICENSE.txt",
                        "SOURCES/apps/tools/future/README.md",
                        "SOURCES/apps/games/README.md",
                        "SOURCES/apps/media/README.md",
                        "SOURCES/apps/can/README.md",
                        "SOURCES/apps/can/LICENSE",
                        "SOURCES/apps/can/THIRD_PARTY_NOTICES.md",
                    },
                )
                self.assertEqual(archive.read("IR/TV/sample.ir"), b"ir remote")
                tv = archive.read("IR/Universal/tv.ir").decode("ascii")
                self.assertEqual(tv.count("Filetype: IR signals file"), 1)
                self.assertLess(tv.index("command: 02"), tv.index("command: 03"))
                self.assertEqual(tv.count("name: Shared"), 2)
                self.assertEqual(tv.count("name: Other"), 1)
                shared = archive.read("IR/Universal/tv/Shared.ir").decode("ascii")
                self.assertEqual(shared.count("Filetype: IR signals file"), 1)
                self.assertEqual(shared.count("name: Shared"), 2)
                self.assertNotIn("name: Other", shared)
                self.assertEqual(archive.read("IR/Universal/tv/Other.ir").count(b"name: Other"), 1)
                self.assertEqual(
                    archive.read("NFC/system/mf_ultralight_c_dict.nfc"),
                    b"00112233445566778899AABBCCDDEEFF",
                )
                self.assertIn(
                    b"0001: Sonic Boom",
                    archive.read("NFC/assets/skylanders.nfc"),
                )
                self.assertIn(
                    b"9421: MOSKOV.VOKZ.",
                    archive.read("NFC/assets/sz_id.nfc"),
                )
                self.assertIn(
                    b"6766: Davis",
                    archive.read("NFC/assets/charlie_gates.nfc"),
                )
                self.assertIn(
                    b"0004: BART",
                    archive.read("NFC/assets/clipper_agencies.nfc"),
                )
                self.assertIn(
                    b"0004:0001: Colma",
                    archive.read("NFC/assets/clipper_zones.nfc"),
                )
                self.assertEqual(len(archive.read("NFC/assets/aic_tables.bin")), 7404)
                self.assertEqual(
                    archive.read("SOURCES/apps/meshtastic/THIRD_PARTY_NOTICES.md"),
                    b"app provenance",
                )

    def test_essential_profile_omits_capture_libraries_without_breaking_core_assets(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            self.create_sources(root)
            apps = root / "build" / "apps"
            full = builder.build_web_assets(root, apps, root / "full.zip", profile="full")
            essential_output = root / "release" / "m1-assets-essential.zip"
            essential = builder.build_web_assets(
                root, apps, essential_output, profile="essential"
            )

            self.assertEqual(essential["profile"], "essential")
            self.assertEqual(essential["fileCount"], 23)
            self.assertLess(essential["fileCount"], full["fileCount"])
            with zipfile.ZipFile(essential_output) as archive:
                names = set(archive.namelist())
                self.assertIn("SubGHz/models_db/models.txt", names)
                self.assertIn("IR/Universal/tv.ir", names)
                self.assertIn("IR/Universal/tv/Shared.ir", names)
                self.assertIn("NFC/system/mf_ultralight_c_dict.nfc", names)
                self.assertIn("apps/Games/snake.m1app", names)
                self.assertNotIn("IR/TV/sample.ir", names)
                self.assertNotIn("IR/TV/Universal_Power.ir", names)
                self.assertNotIn("SubGHz/Doorbells/sample.sub", names)
                self.assertNotIn("SubGHz/playlist/Fans/list.txt", names)
                self.assertNotIn("SOURCES/subghz_playlist/SOURCES.md", names)
                self.assertTrue(
                    all(info.compress_type == zipfile.ZIP_STORED for info in archive.infolist())
                )
            with zipfile.ZipFile(root / "full.zip") as archive:
                names = set(archive.namelist())
                self.assertNotIn("SubGHz/Doorbells/sample.sub", names)
                self.assertNotIn("SubGHz/playlist/Fans/list.txt", names)
                self.assertIn("IR/TV/sample.ir", names)

    def test_rejects_unknown_asset_profile(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            with self.assertRaisesRegex(ValueError, "unknown asset profile"):
                builder.build_web_assets(root, root / "apps", root / "out.zip", "invalid")

    def test_rejects_invalid_universal_source_header(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            self.create_sources(root)
            (root / "ir_database/Fan/Universal_Fan.ir").write_text("invalid", encoding="ascii")
            with self.assertRaisesRegex(ValueError, "invalid universal IR header"):
                builder.build_web_assets(root, root / "build" / "apps", root / "out.zip")

    def test_rejects_empty_external_app(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            self.create_sources(root)
            broken = root / "build/apps/games/broken.m1app"
            broken.write_bytes(make_app(text_size=0))
            with self.assertRaisesRegex(ValueError, "empty .text"):
                builder.build_web_assets(root, root / "build" / "apps", root / "out.zip")

    def test_rejects_missing_external_apps(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            self.create_sources(root)
            for path in (root / "build" / "apps").rglob("*.m1app"):
                path.unlink()
            with self.assertRaisesRegex(ValueError, "no external apps"):
                builder.build_web_assets(root, root / "build" / "apps", root / "out.zip")


if __name__ == "__main__":
    unittest.main()
