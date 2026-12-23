#!/usr/bin/env python3
"""Keep firmware CI and release builds on the same ARM toolchain."""

import pathlib
import re
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]
TOOLCHAIN_URL = re.compile(
    r"https://developer\.arm\.com/[^\s]+/arm-gnu-toolchain-[^\s]+\.tar\.xz"
)


class TestFirmwareToolchainParity(unittest.TestCase):
    def test_pr_and_release_workflows_pin_the_same_toolchain(self):
        workflows = [
            ROOT / ".github" / "workflows" / "ci.yml",
            ROOT / ".github" / "workflows" / "build-release.yml",
        ]
        toolchain_urls = []
        for workflow in workflows:
            with self.subTest(workflow=workflow.name):
                matches = TOOLCHAIN_URL.findall(workflow.read_text(encoding="utf-8"))
                self.assertEqual(len(matches), 1)
                if len(matches) == 1:
                    toolchain_urls.append(matches[0])

        self.assertEqual(len(toolchain_urls), len(workflows))
        self.assertEqual(toolchain_urls[0], toolchain_urls[1])


if __name__ == "__main__":
    unittest.main()
