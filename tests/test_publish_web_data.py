#!/usr/bin/env python3
"""Tests for Web Updater SD-data package generation."""

import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import publish_web_data as publisher


def unpack_bundle(bundle):
    assert bundle[:4] == publisher.BUNDLE_MAGIC
    version, header_size = struct.unpack_from("<BI", bundle, 4)
    header_start = publisher.HEADER_SIZE
    header = json.loads(bundle[header_start:header_start + header_size])
    payload = bundle[header_start + header_size:]
    return version, header, payload


class TestPublishWebData(unittest.TestCase):
    def test_bundle_output_is_deterministic(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            first = root / "first.ir"
            second = root / "second.ir"
            first.write_bytes(b"first")
            second.write_bytes(b"second")

            forward, _ = publisher.build_bundle(
                "ir",
                [(first, "IR/B/second.ir"), (second, "IR/A/first.ir")],
            )
            reverse, _ = publisher.build_bundle(
                "ir",
                [(second, "IR/A/first.ir"), (first, "IR/B/second.ir")],
            )
            self.assertEqual(forward, reverse)

    def test_refuses_to_publish_empty_package(self):
        with self.assertRaisesRegex(ValueError, "has no source files"):
            publisher.build_bundle("ir", [])

    def test_publishes_repo_data_with_m1_sd_destinations_and_integrity(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            (root / "ir_database" / "TV").mkdir(parents=True)
            (root / "ir_database" / "TV" / "sample.ir").write_bytes(b"ir-data")
            (root / "ir_database" / "SOURCES.md").write_text("not installed", encoding="utf-8")
            (root / "subghz_database" / "Doorbells").mkdir(parents=True)
            (root / "subghz_database" / "Doorbells" / "sample.sub").write_bytes(b"sub-data")
            (root / "subghz_database" / "models_db").mkdir()
            (root / "subghz_database" / "models_db" / "models.txt").write_bytes(b"models")
            (root / "subghz_playlist" / "Fans").mkdir(parents=True)
            (root / "subghz_playlist" / "Fans" / "sample.txt").write_bytes(b"playlist")
            output = root / "published"

            manifest = publisher.publish_data_packages(root, output)

            self.assertEqual(set(manifest["packages"]), {"ir", "subghz"})
            for package_id, filename in (
                ("ir", "ir-database.m1pack"),
                ("subghz", "subghz-data.m1pack"),
            ):
                package = manifest["packages"][package_id]
                bundle = (output / filename).read_bytes()
                self.assertEqual(package["size"], len(bundle))
                self.assertEqual(package["sha256"], hashlib.sha256(bundle).hexdigest())
                version, header, payload = unpack_bundle(bundle)
                self.assertEqual(version, publisher.BUNDLE_VERSION)
                self.assertEqual(header["format"], publisher.BUNDLE_VERSION)
                self.assertEqual(package["fileCount"], len(header["files"]))
                for entry in header["files"]:
                    offset = entry["offset"]
                    size = entry["size"]
                    self.assertGreaterEqual(offset, 0)
                    self.assertGreaterEqual(size, 0)
                    self.assertLessEqual(offset + size, len(payload))

            _version, ir_header, ir_payload = unpack_bundle(
                (output / "ir-database.m1pack").read_bytes()
            )
            self.assertEqual([entry["path"] for entry in ir_header["files"]], ["IR/TV/sample.ir"])
            self.assertEqual(ir_payload, b"ir-data")

            _version, sub_header, sub_payload = unpack_bundle(
                (output / "subghz-data.m1pack").read_bytes()
            )
            self.assertEqual(
                [entry["path"] for entry in sub_header["files"]],
                [
                    "SubGHz/Doorbells/sample.sub",
                    "SubGHz/models_db/models.txt",
                    "SubGHz/playlist/Fans/sample.txt",
                ],
            )
            self.assertEqual(sub_payload, b"sub-datamodelsplaylist")

            written_manifest = json.loads(
                (output / "packages.json").read_text(encoding="utf-8")
            )
            self.assertEqual(written_manifest, manifest)

    def test_rejects_unsafe_or_duplicate_destinations(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            source = Path(temp_dir) / "data.bin"
            source.write_bytes(b"x")
            for path in ("IR/../System/settings.cfg", "SubGHz/../IR/remote.ir",
                         "IR/C:/settings.cfg", "IR//empty.ir"):
                with self.subTest(path=path):
                    with self.assertRaisesRegex(ValueError, "unsafe SD-card destination"):
                        publisher.build_bundle("ir", [(source, path)])

            with self.assertRaisesRegex(ValueError, "duplicate SD-card destination"):
                publisher.build_bundle(
                    "ir",
                    [(source, "IR/remote.ir"), (source, "IR/remote.ir")],
                )


if __name__ == "__main__":
    unittest.main()
