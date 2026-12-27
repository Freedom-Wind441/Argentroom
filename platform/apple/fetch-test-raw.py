#!/usr/bin/env python3
"""Download only pinned CC0 Sony/iPhone/OM System RAWs into test bundle, never app."""
import hashlib,json,pathlib,urllib.request
root=pathlib.Path(__file__).resolve().parents[2]
manifest=json.loads((root/'platform/common/tests/raw-specimens-cc0.json').read_text())['specimens']
d=root/'platform/apple/ArgentroomTests/Fixtures';d.mkdir(parents=True,exist_ok=True)
for name in ['sony_a7iii.arw','iphone_xs.dng','iphone12pro.dng','om1.orf','om1ii.orf']:
    record=next(r for r in manifest if r['name']==name)
    assert record['licence']=='CC0-1.0' and record['url'].startswith('https://raw.pixls.us/')
    out=d/record['name']
    with urllib.request.urlopen(record['url'],timeout=90) as response:
        data=response.read(64*1024*1024+1)
    if len(data)>64*1024*1024 or hashlib.sha256(data).hexdigest()!=record['sha256']:
        raise SystemExit('RAW specimen digest or size mismatch')
    out.write_bytes(data)
    print(f"Verified {out.name}: {len(data)} bytes {record['sha256']}")
