# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the canonical Android stock routing metadata into the portable bridge."""
import json
import math
import re
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
routing = json.loads((root / 'app/src/main/assets/silverphase/stock_catalog.json').read_text())['stocks']
optical = root / 'engine/spektra-core/src/main/assets/spektra'
display = json.loads((optical / 'catalog.json').read_text())['stocks']
by_id = {r['id']: r for r in routing}
if len(by_id) != len(routing) or set(by_id) != set(display):
    raise ValueError('native and Android stock catalog identities differ')
rows = []
for id, r in sorted(by_id.items()):
    target = r['targetPrint'] or ''
    if not re.fullmatch(r'[a-zA-Z0-9_-]{1,100}', id) or (target and not re.fullmatch(r'[a-zA-Z0-9_-]{1,100}', target)):
        raise ValueError('invalid canonical stock identity')
    film = r['stage'] == 'filming'
    positive = r['type'] == 'positive'
    silver = r['channelModel'] == 'bw'
    if film and positive != (display[id]['group'] == 'color_reversal'):
        raise ValueError('display reversal grouping disagrees with physical film polarity: ' + id)
    if r['stage'] not in ('filming','printing') or r['type'] not in ('positive','negative') or r['channelModel'] not in ('color','bw'):
        raise ValueError('unknown stock route')
    # Check all three real product sources, not a second manually maintained list.
    document = json.loads((optical / 'profiles' / (id + '.json')).read_text())
    profile = document['info']
    if profile['stage'] != r['stage'] or profile['type'] != r['type'] or profile['channel_model'] != r['channelModel'] or (profile.get('target_print') or '') != target:
        raise ValueError('canonical physical profile and routing metadata disagree: ' + id)
    if (display[id]['kind'] == 'film') != film or bool(display[id].get('monochrome')) != silver or (display[id]['group'] == 'color_reversal') != (positive and film):
        raise ValueError('canonical display metadata disagrees: ' + id)
    if film and not positive:
        paper = by_id.get(target)
        if paper is None or paper['stage'] != 'printing' or silver and paper['channelModel'] != 'bw':
            raise ValueError('negative film has no compatible target: ' + id)
    if (positive or not film) and target:
        raise ValueError('unexpected target stock: ' + id)
    edr = document['data'].get('edr_tone_map')
    has_edr = edr is not None
    if has_edr:
        # Same structural conditions as Profile::EdrToneMap loading; a malformed
        # bundled table must not cause the UI to advertise a real optical effect.
        domain = edr['domain_log2_y']; values = edr['target_log2_y']
        toe,shoulder = edr['toe_y'],edr['shoulder_y']
        if (edr['version'] != 1 or len(domain)!=2 or len(values)<2 or
            not all(math.isfinite(x) for x in [*domain,*values,toe,shoulder]) or
            not domain[1]>domain[0] or not shoulder>toe>0 or film):
            raise ValueError('invalid canonical print expansion table: ' + id)
    available = has_edr and not film and not silver
    rows.append(f'{{"{id}", {str(film).lower()}, {str(positive).lower()}, {str(silver).lower()}, {str(available).lower()}, "{target}"}},')
out = Path(sys.argv[1])
out.parent.mkdir(parents=True, exist_ok=True)
body = '// Generated from the canonical existing catalog; do not edit.\n' + '\n'.join(rows) + '\n'
if not out.is_file() or out.read_text() != body:
    out.write_text(body)
print(f'Validated {len(rows)} canonical portable stock routes.')
