#!/usr/bin/env python3
"""Check actual packed APK inventory and reverse the lossless source transform."""
import argparse
import array
import hashlib
import json
from pathlib import Path
import sys
import zipfile

p = argparse.ArgumentParser()
p.add_argument("--apk", type=Path, required=True)
p.add_argument("--asset-dir", type=Path, required=True)
p.add_argument("--out", type=Path, required=True)
args = p.parse_args()
raw_relative = "spektra/luts/spectral_upsampling/irradiance_xy_tc.npy"
packed_relative = raw_relative.removesuffix(".npy") + ".spkdelta"
raw = (args.asset_dir / raw_relative).read_bytes()
expected = "52f90c724811f5fab80769f8548bf24d08a521eb09e65ab6e016893258d2a783"
assert hashlib.sha256(raw).hexdigest() == expected
with zipfile.ZipFile(args.apk) as z:
    names = set(z.namelist())
    assert "assets/" + raw_relative not in names, "raw duplicate in APK"
    info = z.getinfo("assets/" + packed_relative)
    assert info.compress_type == zipfile.ZIP_DEFLATED, "packer did not deflate transformed bytes"
    compact = z.read(info.filename)
    assert len(compact) == len(raw) + 8 and compact[:8] == b"SPKD1\0\0\0"
    vals = array.array("H")
    vals.frombytes(compact[136:])
    if sys.byteorder != "little": vals.byteswap()
    for stride in (1, 81, 192 * 81):
        dim = 81 if stride == 1 else 192
        for i in range(len(vals)):
            if (i // stride) % dim:
                vals[i] = (vals[i] + vals[i-stride]) & 0xffff
    if sys.byteorder != "little": vals.byteswap()
    restored = compact[8:136] + vals.tobytes()
    assert restored == raw
    assert hashlib.sha256(restored).hexdigest() == expected
    # Verify that all other original engine assets are present byte-for-byte.
    count = 0
    for f in args.asset_dir.rglob("*"):
        if not f.is_file() or f.relative_to(args.asset_dir).as_posix() == raw_relative:
            continue
        path = "assets/" + f.relative_to(args.asset_dir).as_posix()
        assert z.read(path) == f.read_bytes(), path
        count += 1
    report = {"apkBytes":args.apk.stat().st_size,"packedEntryBytes":info.compress_size,
              "uncompressedPackedBytes":info.file_size,"restoredNpySha256":expected,
              "otherEngineAssetsBitExact":count,"rawDuplicate":False}
    args.out.write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))
