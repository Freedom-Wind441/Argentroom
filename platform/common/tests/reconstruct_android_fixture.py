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

def run(source: pathlib.Path, destination: pathlib.Path, standard_materials=False):
    if standard_materials:
        filename="android-standard-materials-manifest.json"
        manifest_sha="fff847e1c4d77a19f80d734f1318d850b79692099720221bc71b036c5fbfbb9d"
        expected="b127ea35d3cf135cb046c83688b69d9627f9fe1b047963ac16de789f4abf08c6"
        expected_size=10_295_547
    else:
        filename="android-actual-manifest.json"
        manifest_sha="21f7b1ff65e1675e046fce95f626a4849683333b5caae227515f253fd01d7a28"
        expected="a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7"
        expected_size=10_295_546
    manifest = pathlib.Path(__file__).with_name(filename).read_bytes()
    if hashlib.sha256(manifest).hexdigest() != manifest_sha:
        raise ValueError("Frozen actual Android manifest differs")
    metadata = json.loads(manifest)
    prefix = b"ARGPROJ\x01" + struct.pack(">I", len(manifest)) + manifest
    if source.stat().st_size != 10_290_665:
        raise ValueError("CC0 source length differs")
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
            if digest.hexdigest() != expected or output.tell() != expected_size:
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
    parser.add_argument("--standard-materials",action="store_true",help="exact Android ordinary materials fixture")
    options = parser.parse_args()
    run(options.source, options.destination, options.standard_materials)
