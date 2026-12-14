#!/usr/bin/env python3
"""Tests for the release SD-card asset archive builder."""

import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import build_web_assets as builder


class TestBuildWebAssets(unittest.TestCase):
    def create_sources(self, root):
        files = {
            "COPYING.txt": "project license",
            "ir_database/TV/sample.ir": "ir remote",
            "ir_database/README.txt": "IR usage",
            "ir_database/SOURCES.md": "IR provenance",
            "subghz_database/Doorbells/sample.sub": "signal",
            "subghz_database/models_db/models.txt": "models",
            "subghz_database/README.md": "Sub-GHz usage",
            "subghz_database/SOURCES.md": "Sub-GHz provenance",
            "subghz_database/LICENSE": "Sub-GHz license",
            "subghz_playlist/Fans/list.txt": "playlist",
            "subghz_playlist/SOURCES.md": "playlist provenance",
            "subghz_playlist/LICENSE": "playlist license",
            "apps/meshtastic/README.md": "app usage",
            "apps/meshtastic/LICENSE": "app license",
            "apps/meshtastic/THIRD_PARTY_NOTICES.md": "app provenance",
            "apps/meshtastic/lib/nanopb/LICENSE.txt": "nanopb license",
            "apps/future/README.md": "future app usage",
            "build/apps/meshtastic/m1-meshtastic.m1app": "app binary",
            "build/apps/future/future.m1app": "future app binary",
        }
        for name, content in files.items():
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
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
            self.assertEqual(first["fileCount"], 6)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertTrue(
                    all(info.compress_type == zipfile.ZIP_DEFLATED for info in archive.infolist())
                )
                self.assertEqual(
                    names,
                    {
                        "IR/TV/sample.ir",
                        "SubGHz/Doorbells/sample.sub",
                        "SubGHz/models_db/models.txt",
                        "SubGHz/playlist/Fans/list.txt",
                        "apps/m1-meshtastic.m1app",
                        "apps/future.m1app",
                        "SOURCES/COPYING.txt",
                        "SOURCES/ir_database/README.txt",
                        "SOURCES/ir_database/SOURCES.md",
                        "SOURCES/subghz_database/README.md",
                        "SOURCES/subghz_database/SOURCES.md",
                        "SOURCES/subghz_database/LICENSE",
                        "SOURCES/subghz_playlist/SOURCES.md",
                        "SOURCES/subghz_playlist/LICENSE",
                        "SOURCES/apps/meshtastic/README.md",
                        "SOURCES/apps/meshtastic/LICENSE",
                        "SOURCES/apps/meshtastic/THIRD_PARTY_NOTICES.md",
                        "SOURCES/apps/meshtastic/lib/nanopb/LICENSE.txt",
                        "SOURCES/apps/future/README.md",
                    },
                )
                self.assertEqual(archive.read("IR/TV/sample.ir"), b"ir remote")
                self.assertEqual(
                    archive.read("SOURCES/apps/meshtastic/THIRD_PARTY_NOTICES.md"),
                    b"app provenance",
                )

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
