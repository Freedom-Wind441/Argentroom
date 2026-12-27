#!/usr/bin/env python3
"""Generate the native HAP resource payload from exact existing Argentroom assets."""
import hashlib,json,pathlib,shutil
root=pathlib.Path(__file__).resolve().parents[2]
harmony=root/'platform/harmony'
out=harmony/'entry/src/main/resources/rawfile'
spektra=root/'engine/spektra-core/src/main/assets/spektra'
covers=root/'app/src/main/assets/silverphase/covers'
out.mkdir(parents=True,exist_ok=True)
for dir in ('spektra','covers','licenses','legal'):
    source={'spektra':spektra,'covers':covers,'licenses':root/'app/src/main/assets/licenses','legal':root/'app/src/main/assets/legal'}[dir]
    dst=out/dir
    if dst.exists():shutil.rmtree(dst)
    shutil.copytree(source,dst)
# Approved original front artwork is retained byte-for-byte; newer flat
# package studies fill the missing cards, including Film Lab and papers.
for art in (root/'app/src/main/assets/silverphase/package-studies').glob('*.webp'):
    target=out/'covers'/art.name
    if not target.exists():shutil.copyfile(art,target)
aliases={'kodak_portra_800_push1':'kodak_portra_800','kodak_portra_800_push2':'kodak_portra_800'}
stocks=json.loads((spektra/'catalog.json').read_text())['stocks']
notes=json.loads((root/'app/src/main/assets/silverphase/stock_field_notes.json').read_text())
assert notes['schema']==1 and set(notes['entries'])==set(stocks),'Stock notes must cover every catalog entry'
def field_note(stock):
    note=notes['entries'][stock]
    publication=notes['sources'][note['source']]
    assert note['basis'] in ('stock','family','process','variant','lab')
    assert note['zh'] and note['en'] and publication['title'] and publication['url'].startswith(('https://','http://'))
    return {'basis':note['basis'],'zh':note['zh'],'en':note['en'],'title':publication['title'],'url':publication['url']}
def material(k,v):
    return {'id':k,'name':v['name'],'group':v['group'],'iso':v.get('iso') or 0,'experimental':bool(v.get('experimental')),'order':v.get('order',0),'cover':(out/'covers'/(aliases.get(k,k)+'.webp')).is_file(),'monochrome':bool(v.get('monochrome')),'note':field_note(k)}
films=[material(k,v) for k,v in stocks.items() if v.get('kind')=='film']
papers=[material(k,v) for k,v in stocks.items() if v.get('kind') in ('print_paper','print_film')]
for items in (films,papers):items.sort(key=lambda f:(f['group'],f['order'],f['name']))
(out/'films.json').write_text(json.dumps({'films':films,'papers':papers},ensure_ascii=False,separators=(',',':')))
assets=[]
for p in sorted((out/'spektra').rglob('*')):
    if p.is_file():
        data=p.read_bytes();assets.append({'path':p.relative_to(out/'spektra').as_posix(),'size':len(data),'sha256':hashlib.sha256(data).hexdigest()})
manifest=json.dumps(assets,separators=(',',':'),sort_keys=True)
(out/'asset-manifest.json').write_text(json.dumps({'identity':hashlib.sha256(manifest.encode()).hexdigest(),'assets':assets},separators=(',',':')))
for d in (harmony/'AppScope/resources/base/media',harmony/'entry/src/main/resources/base/media'):
    d.mkdir(parents=True,exist_ok=True);shutil.copyfile(root/'site/icon.png',d/'app_icon.png')
source=harmony/'entry/src/main/ets/model/FilmCovers.ets'
artwork={v.stem:v.stem for v in (out/'covers').glob('*.webp')}
artwork.update(aliases)
assert all(material(k,v)['cover'] for k,v in stocks.items()),"Every current catalog entry must have real adopted art or documented reuse"
source.write_text('export function filmCover(id: string): Resource {\n  switch (id) {\n'+''.join('    case "'+k+'": return $rawfile("covers/'+v+'.webp");\n' for k,v in sorted(artwork.items()))+'    default: return $r("app.media.app_icon");\n  }\n}\n')
print(f"Prepared {len(assets)} canonical optical assets, {len(films)} film records; {sum(a['size'] for a in assets)} native asset bytes.")
