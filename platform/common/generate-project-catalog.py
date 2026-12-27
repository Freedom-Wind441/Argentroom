# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the canonical Android stock routing metadata into the portable bridge."""
import json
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
    if r['stage'] not in ('filming','printing') or r['type'] not in ('positive','negative') or r['channelModel'] not in ('color','bw'):
        raise ValueError('unknown stock route')
    # Check all three real product sources, not a second manually maintained list.
    profile = json.loads((optical / 'profiles' / (id + '.json')).read_text())['info']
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
    rows.append(f'{{"{id}", {str(film).lower()}, {str(positive).lower()}, {str(silver).lower()}, "{target}"}},')
out = Path(sys.argv[1])
out.parent.mkdir(parents=True, exist_ok=True)
body = '// Generated from the canonical existing catalog; do not edit.\n' + '\n'.join(rows) + '\n'
if not out.is_file() or out.read_text() != body:
    out.write_text(body)
print(f'Validated {len(rows)} canonical portable stock routes.')
