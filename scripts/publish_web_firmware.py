#!/usr/bin/env python3
"""Copy GitHub release firmware into the GitHub Pages site."""

import argparse
import hashlib
import json
import os
from pathlib import Path
from urllib.parse import quote
from urllib.request import Request, urlopen

GITHUB_API = "https://api.github.com"
JSON_ACCEPT = "application/vnd.github+json"
BINARY_ACCEPT = "application/octet-stream"
ASSET_BUNDLES = {
    "assetsBundle": "m1-assets.zip",
    "assetsEssentialBundle": "m1-assets-essential.zip",
}


def read_url(url, accept, token=None):
    headers = {
        "Accept": accept,
        "User-Agent": "m1-web-updater-publisher",
        "X-GitHub-Api-Version": "2022-11-28",
    }
    if token:
        headers["Authorization"] = f"Bearer {token}"
    request = Request(url, headers=headers)
    with urlopen(request, timeout=120) as response:
        return response.read()


def firmware_asset(release):
    if release.get("draft"):
        return None
    return next(
        (asset for asset in release.get("assets", []) if asset.get("name", "").endswith("_wCRC.bin")),
        None,
    )


def assets_bundle(release, name="m1-assets.zip"):
    if release.get("draft"):
        return None
    return next(
        (asset for asset in release.get("assets", []) if asset.get("name") == name),
        None,
    )


def checked_asset_name(asset):
    name = asset.get("name", "")
    if not name.endswith("_wCRC.bin") or name in {".", ".."} or "/" in name or "\\" in name:
        raise ValueError(f"unsafe asset name: {name!r}")
    return name


def checked_bundle_name(asset, expected="m1-assets.zip"):
    name = asset.get("name", "")
    if name != expected:
        raise ValueError(f"unsafe asset bundle name: {name!r}")
    return name


def publish_firmware(repository, output_dir, token=None, limit=20, reader=read_url):
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    releases_url = f"{GITHUB_API}/repos/{repository}/releases?per_page={limit}"
    releases = json.loads(reader(releases_url, JSON_ACCEPT, token))
    manifest = []

    for release in releases:
        asset = firmware_asset(release)
        if asset is None:
            continue
        name = checked_asset_name(asset)
        release_id = release["id"]
        data = reader(asset["url"], BINARY_ACCEPT, token)
        if len(data) != asset.get("size"):
            raise ValueError(
                f"firmware size mismatch for {name}: expected {asset.get('size')}, received {len(data)}"
            )
        release_dir = output_dir / str(release_id)
        release_dir.mkdir(parents=True, exist_ok=True)
        (release_dir / name).write_bytes(data)
        entry = {
            "id": release_id,
            "tagName": release["tag_name"],
            "name": release.get("name") or release["tag_name"],
            "prerelease": bool(release.get("prerelease")),
            "publishedAt": release["published_at"],
            "fwAsset": {
                "name": name,
                "size": len(data),
                "downloadUrl": f"firmware/{release_id}/{quote(name)}",
                "sha256": hashlib.sha256(data).hexdigest(),
            },
        }

        for field, expected_name in ASSET_BUNDLES.items():
            bundle_asset = assets_bundle(release, expected_name)
            if bundle_asset is None:
                continue
            bundle_name = checked_bundle_name(bundle_asset, expected_name)
            bundle_data = reader(bundle_asset["url"], BINARY_ACCEPT, token)
            if len(bundle_data) != bundle_asset.get("size"):
                raise ValueError(
                    f"asset bundle size mismatch for release {release_id}: "
                    f"expected {bundle_asset.get('size')}, received {len(bundle_data)}"
                )
            (release_dir / bundle_name).write_bytes(bundle_data)
            entry[field] = {
                "name": bundle_name,
                "size": len(bundle_data),
                "downloadUrl": f"firmware/{release_id}/{quote(bundle_name)}",
                "sha256": hashlib.sha256(bundle_data).hexdigest(),
            }
        manifest.append(entry)

    manifest_path = output_dir / "releases.json"
    manifest_path.write_text(
        json.dumps({"releases": manifest}, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"Published {len(manifest)} firmware release(s)")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repository", required=True, help="GitHub owner/repository")
    parser.add_argument("--output", required=True, type=Path, help="Pages firmware output directory")
    parser.add_argument("--limit", type=int, default=20, choices=range(1, 101), metavar="1..100")
    args = parser.parse_args()
    publish_firmware(
        args.repository,
        args.output,
        token=os.environ.get("GH_TOKEN"),
        limit=args.limit,
    )


if __name__ == "__main__":
    main()
