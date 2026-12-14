#!/usr/bin/env python3
"""Tests for the GitHub Pages firmware manifest publisher."""

import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "scripts"))
import publish_web_firmware as publisher


class TestPublishWebFirmware(unittest.TestCase):
    def setUp(self):
        self.image = b"synthetic-firmware-image"
        self.release = {
            "id": 10,
            "tag_name": "v0.0.0.1",
            "name": "Synthetic release",
            "draft": False,
            "prerelease": False,
            "published_at": "2026-01-01T00:00:00Z",
            "assets": [
                {
                    "id": 20,
                    "name": "M1_Hapax_v0.0.0.1.bin",
                    "size": 4,
                    "url": "https://api.github.test/assets/raw",
                },
                {
                    "id": 21,
                    "name": "M1_Hapax_v0.0.0.1_wCRC.bin",
                    "size": len(self.image),
                    "url": "https://api.github.test/assets/crc",
                },
            ],
        }

    def test_publishes_same_origin_manifest_and_crc_image(self):
        requests = []

        def reader(url, accept, token=None):
            requests.append((url, accept, token))
            if url.endswith("/releases?per_page=20"):
                return json.dumps([self.release]).encode()
            self.assertEqual(url, "https://api.github.test/assets/crc")
            return self.image

        with tempfile.TemporaryDirectory() as temp_dir:
            output = Path(temp_dir)
            releases = publisher.publish_firmware(
                "example/project", output, token="test-token", reader=reader
            )

            self.assertEqual(
                (output / "10" / self.release["assets"][1]["name"]).read_bytes(),
                self.image,
            )
            manifest = json.loads((output / "releases.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["releases"], releases)
            asset = releases[0]["fwAsset"]
            self.assertEqual(
                asset["downloadUrl"],
                "firmware/10/M1_Hapax_v0.0.0.1_wCRC.bin",
            )
            self.assertEqual(asset["sha256"], hashlib.sha256(self.image).hexdigest())
            self.assertNotIn("rawAsset", releases[0])
            self.assertEqual(requests[0][1:], ("application/vnd.github+json", "test-token"))
            self.assertEqual(requests[1][1:], ("application/octet-stream", "test-token"))

    def test_skips_drafts_prereleases_without_images_and_plain_binaries(self):
        draft = dict(self.release, id=1, draft=True)
        no_image = dict(self.release, id=2, assets=[])
        plain_only = dict(self.release, id=3, assets=[self.release["assets"][0]])
        prerelease = dict(self.release, id=4, prerelease=True)

        def reader(url, accept, token=None):
            if accept == "application/vnd.github+json":
                return json.dumps([draft, no_image, plain_only, prerelease, self.release]).encode()
            return self.image

        with tempfile.TemporaryDirectory() as temp_dir:
            releases = publisher.publish_firmware("example/project", Path(temp_dir), reader=reader)

        self.assertEqual([release["id"] for release in releases], [4, 10])

    def test_duplicate_filenames_use_release_specific_paths(self):
        older_image = b"older-synthetic-firmware"
        older_release = dict(self.release, id=9, tag_name="v0.0.0.0")
        older_release["assets"] = [
            dict(
                self.release["assets"][1],
                size=len(older_image),
                url="https://api.github.test/assets/older-crc",
            )
        ]

        def reader(url, accept, token=None):
            if accept == "application/vnd.github+json":
                return json.dumps([self.release, older_release]).encode()
            if url == "https://api.github.test/assets/crc":
                return self.image
            if url == "https://api.github.test/assets/older-crc":
                return older_image
            raise AssertionError(f"unexpected asset URL: {url}")

        with tempfile.TemporaryDirectory() as temp_dir:
            output = Path(temp_dir)
            releases = publisher.publish_firmware("example/project", output, reader=reader)
            name = self.release["assets"][1]["name"]

            self.assertEqual((output / "10" / name).read_bytes(), self.image)
            self.assertEqual((output / "9" / name).read_bytes(), older_image)
            self.assertNotEqual(
                releases[0]["fwAsset"]["downloadUrl"],
                releases[1]["fwAsset"]["downloadUrl"],
            )
            self.assertEqual(
                releases[0]["fwAsset"]["sha256"],
                hashlib.sha256(self.image).hexdigest(),
            )
            self.assertEqual(
                releases[1]["fwAsset"]["sha256"],
                hashlib.sha256(older_image).hexdigest(),
            )

    def test_rejects_size_mismatch(self):
        def reader(url, accept, token=None):
            if accept == "application/vnd.github+json":
                return json.dumps([self.release]).encode()
            return b"truncated"

        with tempfile.TemporaryDirectory() as temp_dir:
            with self.assertRaisesRegex(ValueError, "size mismatch"):
                publisher.publish_firmware("example/project", Path(temp_dir), reader=reader)
            self.assertFalse((Path(temp_dir) / "releases.json").exists())

    def test_publishes_release_matched_meshtastic_app(self):
        app_data = b"synthetic-meshtastic-app"
        release = dict(self.release)
        release["assets"] = self.release["assets"] + [{
            "id": 22,
            "name": "m1-meshtastic.m1app",
            "size": len(app_data),
            "url": "https://api.github.test/assets/meshtastic",
        }]

        def reader(url, accept, token=None):
            if accept == "application/vnd.github+json":
                return json.dumps([release]).encode()
            if url.endswith("/meshtastic"):
                return app_data
            return self.image

        with tempfile.TemporaryDirectory() as temp_dir:
            output = Path(temp_dir)
            releases = publisher.publish_firmware(
                "example/project", output, reader=reader
            )

            app_asset = releases[0]["meshtasticAsset"]
            self.assertEqual(
                (output / "10" / "m1-meshtastic.m1app").read_bytes(),
                app_data,
            )
            self.assertEqual(
                app_asset["downloadUrl"],
                "firmware/10/m1-meshtastic.m1app",
            )
            self.assertEqual(app_asset["sha256"], hashlib.sha256(app_data).hexdigest())

    def test_rejects_meshtastic_app_size_mismatch(self):
        release = dict(self.release)
        release["assets"] = self.release["assets"] + [{
            "id": 22,
            "name": "m1-meshtastic.m1app",
            "size": 20,
            "url": "https://api.github.test/assets/meshtastic",
        }]

        def reader(url, accept, token=None):
            if accept == "application/vnd.github+json":
                return json.dumps([release]).encode()
            if url.endswith("/meshtastic"):
                return b"truncated"
            return self.image

        with tempfile.TemporaryDirectory() as temp_dir:
            with self.assertRaisesRegex(ValueError, "Meshtastic app size mismatch"):
                publisher.publish_firmware(
                    "example/project", Path(temp_dir), reader=reader
                )

    def test_rejects_unsafe_asset_name(self):
        release = dict(self.release)
        release["assets"] = [dict(self.release["assets"][1], name="../unsafe_wCRC.bin")]

        def reader(url, accept, token=None):
            return json.dumps([release]).encode()

        with tempfile.TemporaryDirectory() as temp_dir:
            with self.assertRaisesRegex(ValueError, "unsafe asset name"):
                publisher.publish_firmware("example/project", Path(temp_dir), reader=reader)


if __name__ == "__main__":
    unittest.main()
