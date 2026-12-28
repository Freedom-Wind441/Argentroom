#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Derive only the 128-invocation geometry from the qualified 256 source.
Never regenerate the qualified original SPIR-V or edit its arithmetic.
"""
import argparse
import hashlib
import pathlib as P
import re
import struct
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument('--glslang', default='glslangValidator')
p.add_argument('--validator', default='spirv-val')
p.add_argument('--check', action='store_true')
a = p.parse_args()
root = P.Path(__file__).resolve().parents[2] / 'engine/spektra-core/src/main/cpp/gpu'
source = (root / 'halation_scatter.comp').read_text()
changes = [
    ('local_size_y = 8', 'local_size_y = 4', 1),
    ('kThreadsPerGroup = 256u', 'kThreadsPerGroup = 128u', 1),
    ('// 32 x 8', '// 32 x 4', 1),
    ('k < 4u; ++k', 'k < 8u; ++k', 2),
    ('local.y + k * 8u', 'local.y + k * 4u', 8),
]
for old, new, count in changes:
    assert source.count(old) == count, (old, source.count(old), count)
    source = source.replace(old, new)
source = source.replace(
    '#version 450\n',
    '#version 450\n// Generated 32x4 geometry variant of halation_scatter.comp. See tools/perf_lab/generate_halation_workgroup.py.\n',
    1,
)
path = root / 'halation_scatter_128.comp'
inc = root / 'halation_scatter_128_spv.inc'

if a.check:
    assert path.read_text() == source, 'geometry variant is not derived from original'
    manifest = dict(line.strip().split()[::-1] for line in
                    (root / 'pointwise_spirv.sha256').read_text().splitlines()
                    if re.fullmatch(r'[0-9A-Fa-f]{64}\s+\S+', line.strip()))
    for f in (path, inc):
        # Normalise CRLF for Windows source trees, as the qualified manifest does.
        assert hashlib.sha256(f.read_bytes().replace(b'\r\n', b'\n')).hexdigest() == manifest[f.name].lower(), f
    raise SystemExit(0)

path.write_text(source)
with tempfile.TemporaryDirectory() as d:
    spv = P.Path(d) / 'shader.spv'
    subprocess.run([a.glslang, '-V', '--target-env', 'vulkan1.1', '-S', 'comp', str(path), '-o', str(spv)], check=True)
    subprocess.run([a.validator, '--target-env', 'vulkan1.1', str(spv)], check=True)
    words = struct.unpack('<' + 'I' * (spv.stat().st_size // 4), spv.read_bytes())
    rows = [','.join(f'0x{x:08x}' for x in words[i:i+4]) for i in range(0, len(words), 4)]
    inc.write_text('{' + ',\n'.join(rows) + '}\n')
    print('SPIR-V words', len(words), 'bytes', spv.stat().st_size)
