# SPDX-License-Identifier: GPL-3.0-or-later
"""Optional independent codec checks on known fixtures only. No user input."""
import hashlib
from pathlib import Path
import struct
import sys
import urllib.request

import pillow_heif as ph
from PIL import Image

out = Path(sys.argv[1])
out.mkdir(exist_ok=True)
print(ph.__version__, ph.libheif_info())
for label, primaries, transfer in [('p3', 12, 13), ('hlg', 9, 18)]:
    row = b''.join(struct.pack('<HHH', *([i << 6] * 3)) * 16 for i in range(512, 520))
    chart = ph.from_bytes('RGB;16', (128, 64), row * 64)
    chart.save(out / (label + '-10.heic'), quality=-1, chroma=444,
               color_primaries=primaries, transfer_characteristics=transfer,
               matrix_coefficients=0, full_range_flag=1, save_nclx_profile=True)

samples = {
    'apple.heic': (
        'https://media.githubusercontent.com/media/johncf/apple-hdr-heic/'
        'e64716c29abc91a3b40543d7c47fb0f526608982/tests/data/hdr-sample.heic',
        'c690fa4ecc6ae71ee9a926de869a95835a5d41e764ccbc200647e2fb9d0800cc', 10),
    'iso.heic': (
        'https://raw.githubusercontent.com/bigcat88/pillow_heif/'
        '40f34d4f14516c958334044321c1472c33b4e817/tests/images/heif_special/aux_YCbCr.heic',
        '8deae321c3b6424f97ab5d57d022e0a79ac35278149c0de7796261b8981f50b0', 37),
}
for name, (url, expected, _) in samples.items():
    path = out / name
    if path.exists():
        data = path.read_bytes()
    else:
        with urllib.request.urlopen(url, timeout=30) as response:
            data = response.read(2_000_000)
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError('hash mismatch for ' + name)
    path.write_bytes(data)

base = Path(__file__).resolve().parents[2] / 'platform/apple/ArgentroomTests/Fixtures'
names = ['alpha', 'p3-primary-second', 'p3-icc', 'pq-10bit-steps',
         'srgb-10bit-steps', 'real-scene-p3-small']
for path in [base / (name + '.heic') for name in names] + [
        out / name for name in ['p3-10.heic', 'hlg-10.heic', *samples]]:
    f = ph.open_heif(path, convert_hdr_to_8bit=False)
    bits = f.info['bit_depth']
    nclx = f.info.get('nclx_profile', {})
    cp, tc = nclx.get('color_primaries'), nclx.get('transfer_characteristics')
    print(path.name, hashlib.sha256(path.read_bytes()).hexdigest(),
          'index', f.primary_index, f.size, f.mode, bits, cp, tc, 'decoded bytes', len(f.data))
    if path.stem == 'p3-primary-second':
        assert len(f) == 2 and f.primary_index == 1 and f.size == (96, 64) and bits == 8
        assert (cp, tc) == (12, 13) and f[0].size == (64, 64)
    if path.stem in ('p3-10', 'hlg-10', 'pq-10bit-steps', 'srgb-10bit-steps'):
        assert bits == 10 and f.mode == 'RGB;16'
        steps = [struct.unpack_from('<H', f.data, i * 16 * 6)[0] >> 6 for i in range(8)]
        print('  10-bit codes', steps)
        assert steps == list(range(512, 520))
        assert (cp, tc) == {'p3-10': (12, 13), 'hlg-10': (9, 18), 'pq-10bit-steps': (9, 16),
                            'srgb-10bit-steps': (1, 13)}[path.stem]
    if path.name in samples:
        exif = Image.Exif()
        exif.load(f.info['exif'])
        print('  Exif make and model', exif.get(271), exif.get(272))
        aux_id = samples[path.name][2]
        assert list(f.info['aux'].values()) == [[aux_id]]
        m = f[f.primary_index].get_aux_image(aux_id)
        print('  aux', f.info['aux'], m.size, m.mode, 'decoded bytes', len(m.data))
        assert m.size == ((756, 425) if aux_id == 10 else (1000, 462))
