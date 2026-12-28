# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the CLI on real files, rebuilt BMFF envelopes and malformed metadata."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
fixtures = root / 'platform/apple/ArgentroomTests/Fixtures'
exe = Path(sys.argv[1]).resolve()
extra = Path(sys.argv[2]) if len(sys.argv) > 2 else None
count = 0


def run(path, expect):
    global count
    result = subprocess.run([exe, path], text=True, capture_output=True)
    if expect is None:
        assert (result.returncode, result.stdout) == (1, 'reject\n'), (path, result)
    else:
        assert result.returncode == 0, (path, result)
        print(path.name, result.stdout.strip())
        fields = dict(x.split('=') for x in result.stdout.split())
        assert all(fields[k] == str(v) for k, v in expect.items()), (path, fields, expect)
    count += 1


def change(data, tag, offset, value, last=False):
    i = (data.rindex if last else data.index)(tag) + offset
    assert 0 <= i <= len(data) - len(value)
    return data[:i] + value + data[i + len(value):]


def box(tag, payload, wide=False):
    if wide:
        return struct.pack('>I4sQ', 1, tag, 16 + len(payload)) + payload
    return struct.pack('>I4s', 8 + len(payload), tag) + payload


def payload(data, tag):
    i = data.index(tag)
    n = int.from_bytes(data[i - 4:i], 'big')
    return data[i + 4:i - 4 + n]


def wide_ids(src, overflow=False, colour=True):
    # File offset and length are both 64-bit. Item ID deliberately exceeds 16 bits.
    def pack(fmt, *args):
        return struct.pack('>' + fmt, *args)

    item = 0x10003
    ftyp = box(b'ftyp', payload(src, b'ftyp'))
    media = payload(src, b'mdat')
    mdat = box(b'mdat', media, wide=True)
    hdlr = box(b'hdlr', payload(src, b'hdlr'))
    pitm = box(b'pitm', pack('II', 1 << 24, item))
    infe = box(b'infe', pack('IIH', 3 << 24, item, 0) + b'hvc1\0')
    iinf = box(b'iinf', pack('II', 1 << 24, 1) + infe)
    offset = (1 << 64) - 1 if overflow else len(ftyp) + 16
    iloc = box(
        b'iloc', pack('IHIIHHQHQQ', 2 << 24, 0x8880, 1, item, 0, 0, offset, 1, 1 if overflow else 0, len(media)))
    ipco = box(b'ipco', payload(src, b'ipco'))
    ipma = box(b'ipma', pack('IIIB5H', (1 << 24) | 1, 1, item, 5, 0x8001, 2, 3, 5, 0x8004))
    if not colour:
        ipma = box(b'ipma', pack('IIIB4H', (1 << 24) | 1, 1, item, 4, 0x8001, 3, 5, 0x8004))
    return ftyp + mdat + box(b'meta', bytes(4) + hdlr + pitm + iinf + iloc + box(b'iprp', ipco + ipma))


for name, expected in {
    'p3-primary-second': dict(id=2, grid=0, ispe='96x64', aperture='96x64', sdr_candidate=1, depth=8, colour='display-p3', nclx='12/13/0/1'),
    'p3-primary-rotated': dict(id=2, depth=8, aperture='96x64', turns=1, transforms=1, sdr_candidate=1),
    'p3-icc': dict(id=1, depth=8, icc=1, colour='unknown', sdr_candidate=1),
    'real-scene-p3-small': dict(id=1, depth=8, ispe='192x128', icc=1, colour='unknown'),
    'srgb-10bit-steps': dict(id=1, depth=10, colour='srgb', ispe='128x64', aperture='128x32', sdr_candidate=1),
    'pq-10bit-steps': dict(id=1, depth=10, colour='pq', nclx='9/16/0/1', sdr_candidate=0),
    'alpha': dict(id=1, depth=8, alpha=1, gain_id=0, sdr_candidate=0),
}.items():
    run(fixtures / (name + '.heic'), dict(expected, gain_id=0))

multi = (fixtures / 'p3-primary-second.heic').read_bytes()
pq = (fixtures / 'pq-10bit-steps.heic').read_bytes()
icc = (fixtures / 'p3-icc.heic').read_bytes()
alpha = (fixtures / 'alpha.heic').read_bytes()
bad = {
    'tiny-box': change(multi, b'ftyp', -4, bytes(3) + b'\x07'),
    'zero-box': change(multi, b'mdat', -4, bytes(4)),
    'wide-overflow': change(multi, b'mdat', -4, struct.pack('>I4sQ', 1, b'mdat', 2**64-1)),
    'duplicate-meta': multi + box(b'meta', bytes(4)),
    'boxes': multi + box(b'free', b'') * 4096,
    'trailing': multi + b'\0',
    'no-primary': change(multi, b'pitm', 0, b'free'),
    'wrong-handler': change(multi, b'pict', 0, b'vide'),
    'missing-id': change(multi, b'pitm', 9, b'\x03'),
    'hidden': change(multi, b'infe', 7, b'\x01', True),
    'metadata-primary': change(multi, b'hvc1', 0, b'Exif', True),
    'duplicate-id': change(multi, b'infe', 9, b'\x01', True),
    'overlap': change(multi, b'iloc', 34, b'\x02E'),
    'bad-offset': change(multi, b'iloc', 32, b'\xff' * 4),
    'external': change(multi, b'iloc', 15, b'\x01'),
    'bad-property': change(multi, b'ipma', 23, b'\x7f'),
    'essential': change(multi, b'hvcC', 0, b'zzzz', True),
    'duplicate-colour': change(multi, b'ipma', 25, b'\x02'),
    'wrong-colour': change(multi, b'ipma', 23, b'\x02'),
    'vui-conflict': change(pq, b'nclx', 7, b'\x0d'),
    'icc-size': change(icc, b'prof', 4, bytes(4)),
    'impossible-dimensions': change(multi, b'ispe', 8, b'\xff' * 4, True),
    'sps-size-conflict': change(multi, b'ispe', 11, b'\x40', True),
    'zero-crop-denom': change(pq, b'clap', 8, bytes(4)),
    'crop-outside': change(pq, b'clap', 20, b'\x7f'),
    'mixed-depth': change(pq, b'pixi', 9, b'\x08'),
    'config-vs-pixi': change(pq, b'hvcC', 21, b'\xf8\xf8'),
    'config-and-pixi-vs-sps': change(change(pq, b'hvcC', 21, b'\xf8\xf8'), b'pixi', 9, b'\x08'*3),
    'false-primary-image': change(pq, b'mdat', 8, b'\x00'),
    'nal-length': change(pq, b'mdat', 4, b'\xff'*4),
    'aux-primary': change(alpha, b'pitm', 9, b'\x02'),
    'unknown-aux': change(alpha, b'auxid:1', 6, b'9'),
    'overflow64': wide_ids(pq, True),
}
if extra:
    run(extra / 'p3-10.heic', dict(depth=10, colour='display-p3', nclx='12/13/0/1', sdr_candidate=1))
    run(extra / 'hlg-10.heic', dict(depth=10, colour='hlg', nclx='9/18/0/1', sdr_candidate=0))
    run(extra / 'apple.heic', dict(grid=1, depth=8, id=7, gain_id=10, gain='apple-aux', colour='unknown', sdr_candidate=0))
    run(extra / 'iso.heic', dict(grid=1, depth=8, id=33, gain_id=37, gain='iso-tmap', colour='unknown', sdr_candidate=0))
    apple = (extra / 'apple.heic').read_bytes()
    iso = (extra / 'iso.heic').read_bytes()
    bad.update({
        'orphan-aux': change(apple, b'auxl', 9, b'\x01'),
        'aux-spoof': change(apple, b'hdrgainmap', 0, b'H'),
        'wrong-grid': change(apple, b'idat', 7, b'\x03'),
        'tile-cycle': change(apple, b'dimg', 9, b'\x07'),
        'tile-repeat': change(apple, b'dimg', 11, b'\x01'),
        'tmap-no-brand': change(iso, b'tmap', 0, b'free'),
        'tmap-wrong-alternative': change(iso, b'altr', 19, b'\x25', True),
        'tmap-order': change(iso, b'dimg', 8, b'\0%\0!', True),
        'tmap-version': change(iso, b'idat', 20, b'\x01', True),
        'tmap-zero-gamma': change(iso, b'idat', 58, bytes(4), True),
    })

with tempfile.TemporaryDirectory() as folder:
    path = Path(folder) / 'wide.heic'
    path.write_bytes(wide_ids(pq))
    run(path, dict(id=65539, depth=10, colour='pq'))
    path = Path(folder) / 'no-associated-colour.heic'
    path.write_bytes(wide_ids(pq, colour=False))
    run(path, dict(depth=10, colour='unknown', icc=0))
    if extra:
        # This file puts meta after mdat. Strip the vendor auxl and auxC association
        # without moving coded data or changing the tmap graph, idat or iloc.
        meta = payload(iso, b'meta')
        refs = payload(meta, b'iref')
        new_refs = refs.replace(box(b'auxl', bytes.fromhex('002500010021')), b'')
        assert len(new_refs) == len(refs) - 14
        props = payload(meta, b'iprp')
        assoc = payload(props, b'ipma')
        new_assoc = assoc.replace(bytes.fromhex('0025048a8b058c'), bytes.fromhex('0025038a8b05'))
        assert len(new_assoc) == len(assoc) - 1
        new_props = props.replace(box(b'ipma', assoc), box(b'ipma', new_assoc))
        meta2 = meta.replace(box(b'iref', refs), box(b'iref', new_refs))
        meta2 = meta2.replace(box(b'iprp', props), box(b'iprp', new_props))
        path = Path(folder) / 'iso-without-vendor-aux.heic'
        path.write_bytes(iso.replace(box(b'meta', meta), box(b'meta', meta2)))
        run(path, dict(id=33, gain_id=37, gain='iso-tmap', colour='unknown', sdr_candidate=0))
    path = Path(folder) / 'first.heic'
    path.write_bytes(change(multi, b'pitm', 9, b'\x01'))
    run(path, dict(id=1, ispe='64x64', colour='srgb'))
    path = Path(folder) / 'decoy.heic'
    path.write_bytes(multi + box(b'free', b'auxCurn:com:apple:photo:2020:aux:hdrgainmap\0tmapnclx'))
    run(path, dict(id=2, gain_id=0, colour='display-p3'))
    for name, data in bad.items():
        path = Path(folder) / (name + '.heic')
        path.write_bytes(data)
        run(path, None)
print('PASS', count, 'CLI cases including', len(bad), 'expected rejects')
