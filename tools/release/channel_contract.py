#!/usr/bin/env python3
"""Read-only channel policy checks. Does NOT publish, sign, or upload any APK.
Use with checks on the downloaded, original-signed APKs and immutable tag/source.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import re
from pathlib import Path

REPO = "zy839971925-zyy/Argentroom"
WEB = f"https://github.com/{REPO}/releases"
TAG = re.compile(r"v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)")
APK_LIMIT = 256 * 1024 * 1024


def require(valid, message):
    if not valid:
        raise ValueError(message)


def version(tag):
    require(isinstance(tag, str) and len(tag) <= 32, "Invalid tag")
    match = TAG.fullmatch(tag)
    require(match is not None, "Expected canonical vMAJOR.MINOR.PATCH")
    parts = tuple(map(int, match.groups()))
    require(all(x <= 2147483647 for x in parts), "Version component overflow")
    return parts


def upgrade(new_tag, new_code, old_tag, old_code):
    """One shared sequence, not separate Stable/Beta version namespaces."""
    require(type(old_code) is int and type(new_code) is int and
            0 < old_code < new_code <= 2_100_000_000,
            "Both channels must increase Android versionCode globally")
    require(version(new_tag) > version(old_tag),
            "Both channels must increase visible numeric version globally")


def identity(meta, prerelease):
    """Only official, published releases; one canonical uploaded APK."""
    tag = meta["tag_name"]
    version(tag)
    require(meta.get("draft") is False and meta.get("prerelease") is prerelease,
            "Unexpected draft/channel")
    require(meta.get("html_url") == f"{WEB}/tag/{tag}", "Unexpected repository/tag")
    require(type(meta.get("id")) is int and meta["id"] > 0, "Missing release ID")
    assets = meta.get("assets")
    require(isinstance(assets, list) and len(assets) == 1, "Expected only one APK")
    asset = assets[0]
    name = f"Argentroom-{tag}.apk"
    require(asset.get("name") == name and asset.get("state") == "uploaded" and
            asset.get("browser_download_url") == f"{WEB}/download/{tag}/{name}",
            "Unexpected APK asset")
    require(type(asset.get("id")) is int and asset["id"] > 0, "Missing asset ID")
    require(type(asset.get("size")) is int and 0 < asset["size"] <= APK_LIMIT,
            "APK size out of bounds")
    digest = asset.get("digest")
    require(isinstance(digest, str) and re.fullmatch(r"sha256:[0-9a-f]{64}", digest),
            "Missing trusted release asset digest")
    return meta["id"], tag, asset["id"], name, asset["size"], digest


def verify_bytes(record, path):
    require(path.is_file() and not path.is_symlink(), "Missing regular APK")
    require(path.stat().st_size == record[4], "APK size mismatch")
    with path.open("rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    require(f"sha256:{digest}" == record[5], "APK digest mismatch")
    return digest


def promotion(beta, stable, beta_code, stable_code, apk, stable_apk, expected_sha, support_manifest):
    before = identity(beta, True)
    previous = identity(stable, False)
    upgrade(before[1], beta_code, previous[1], stable_code)
    verify_bytes(previous, stable_apk)
    digest = verify_bytes(before, apk)
    require(re.fullmatch(r"[0-9a-f]{64}", expected_sha) is not None and digest == expected_sha,
            "APK differs from explicitly reviewed candidate")
    # Retained release-support manifest is fetched from a pinned commit, not a branch URL.
    exact = f"{digest}  {before[3]}"
    matches = [line for line in support_manifest.splitlines() if line.endswith("  " + before[3])]
    require(matches == [exact], "APK differs from immutable publication manifest")
    return before


def check_promoted(before, after, latest):
    """Compare ID, tag and asset ID/name/digest/size after metadata-only edit."""
    require(identity(after, False) == before, "Release/asset changed during promotion")
    require(identity(latest, False) == before, "Promotion did not become Stable latest")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--beta-json", type=Path, required=True)
    parser.add_argument("--stable-json", type=Path, required=True)
    parser.add_argument("--beta-code", type=int, required=True)
    parser.add_argument("--stable-code", type=int, required=True)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--stable-apk", type=Path, required=True)
    parser.add_argument("--reviewed-digest", required=True)
    parser.add_argument("--support-manifest", type=Path, required=True)
    parser.add_argument("--after-json", type=Path)
    parser.add_argument("--latest-json", type=Path)
    args = parser.parse_args()
    def load(p):
        require(p.stat().st_size <= 1024 * 1024, "Metadata too large")
        return json.loads(p.read_text(encoding="utf-8"))
    try:
        before = promotion(load(args.beta_json), load(args.stable_json),
            args.beta_code, args.stable_code, args.apk, args.stable_apk,
            args.reviewed_digest, args.support_manifest.read_text(encoding="utf-8"))
        require(bool(args.after_json) == bool(args.latest_json), "Provide both post-promotion JSON files")
        if args.after_json:
            check_promoted(before, load(args.after_json), load(args.latest_json))
        print("Channel metadata and APK bytes verified:", before)
    except (ValueError, TypeError, KeyError, OSError) as error:
        parser.exit(1, f"Channel contract failed: {error}\n")


if __name__ == "__main__":
    main()
