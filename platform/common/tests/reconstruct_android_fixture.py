#!/usr/bin/env python3
"""Reproduce the frozen Android CI test document byte-for-byte, not a new export.

The exact manifest was extracted from the actual Android test run identified
in ANDROID_PROJECT_EVIDENCE.md. The image is a pinned public CC0 original.
No private user images or production assets are included.
"""
import argparse
import hashlib
import json
import os
import pathlib
import struct
import tempfile

def run(source: pathlib.Path, destination: pathlib.Path):
    manifest = pathlib.Path(__file__).with_name("android-actual-manifest.json").read_bytes()
    if hashlib.sha256(manifest).hexdigest() != "21f7b1ff65e1675e046fce95f626a4849683333b5caae227515f253fd01d7a28":
        raise ValueError("Frozen actual Android manifest differs")
    metadata = json.loads(manifest)
    prefix = b"ARGPROJ\x01" + struct.pack(">I", len(manifest)) + manifest
    if source.stat().st_size != 10_290_665:
        raise ValueError("CC0 source length differs")
    expected = "a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7"
    digest, total, original = hashlib.sha256(), 0, hashlib.sha256()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=destination.parent, delete=False) as output:
        temporary = pathlib.Path(output.name)
        try:
            output.write(prefix)
            digest.update(prefix)
            with source.open("rb") as camera:
                while block := camera.read(1 << 20):
                    total += len(block)
                    if total > metadata["sourceBytes"]:
                        raise ValueError("Unexpected source data")
                    output.write(block)
                    original.update(block)
                    digest.update(block)
            if total != metadata["sourceBytes"] or original.hexdigest() != metadata["sourceSha256"]:
                raise ValueError("CC0 source SHA-256 differs")
            footer = digest.digest()
            output.write(footer)
            digest.update(footer)
            if digest.hexdigest() != expected or output.tell() != 10_295_546:
                raise ValueError("Reconstructed package differs from actual Android artifact")
            output.flush()
            os.fsync(output.fileno())
            output.close()
            os.replace(temporary, destination)
        finally:
            temporary.unlink(missing_ok=True)
    print(f"Reproduced frozen Android package {destination}: {destination.stat().st_size} bytes {expected}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=pathlib.Path)
    parser.add_argument("destination", type=pathlib.Path)
    options = parser.parse_args()
    run(options.source, options.destination)
