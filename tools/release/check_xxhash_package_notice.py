#!/usr/bin/env python3
"""Check the exact bundled xxHash BSD-2-Clause source notice across APK/IPA/HAP.
SPDX-License-Identifier: GPL-3.0-only
"""
import hashlib
import pathlib
import sys
import zipfile

EXPECTED = "6ffedbc0f7878612d2b23589f1ff2ab15633e1df7963a5d9fc750ec5500c7e7a"
path = pathlib.Path(sys.argv[1])
with zipfile.ZipFile(path) as archive:
    entries = archive.namelist()
    matches = [name for name in entries if name.endswith("/legal/xxhash/LICENSE.txt")]
    assert len(matches) == 1, "missing or ambiguous bundled xxHash notice"
    assert archive.getinfo(matches[0]).file_size == 1389
    assert hashlib.sha256(archive.read(matches[0])).hexdigest() == EXPECTED
    notices = [name for name in entries if name.endswith("/legal/argentroom/NOTICE.md")]
    assert len(notices) == 1 and archive.getinfo(notices[0]).file_size <= 65536
    assert b"xxHash 0.8.3" in archive.read(notices[0])
    print(f"{path.name}: exact BSD-2-Clause notice {matches[0]} SHA-256 {EXPECTED}")
