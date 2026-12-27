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
stocks=json.loads((spektra/'catalog.json').read_text())['stocks']
films=[{'id':k,'name':v['name'],'group':v['group'],'iso':v.get('iso') or 0,'experimental':bool(v.get('experimental')),'order':v.get('order',0),'cover':(covers/(k+'.webp')).is_file()} for k,v in stocks.items() if v.get('kind')=='film']
films.sort(key=lambda f:(f['group'],f['order'],f['name']))
(out/'films.json').write_text(json.dumps(films,ensure_ascii=False,separators=(',',':')))
assets=[]
for p in sorted((out/'spektra').rglob('*')):
    if p.is_file():
        data=p.read_bytes();assets.append({'path':p.relative_to(out/'spektra').as_posix(),'size':len(data),'sha256':hashlib.sha256(data).hexdigest()})
manifest=json.dumps(assets,separators=(',',':'),sort_keys=True)
(out/'asset-manifest.json').write_text(json.dumps({'identity':hashlib.sha256(manifest.encode()).hexdigest(),'assets':assets},separators=(',',':')))
for d in (harmony/'AppScope/resources/base/media',harmony/'entry/src/main/resources/base/media'):
    d.mkdir(parents=True,exist_ok=True);shutil.copyfile(root/'site/icon.png',d/'app_icon.png')
source=harmony/'entry/src/main/ets/model/FilmCovers.ets'
source.write_text('export function filmCover(id: string): Resource {\n  switch (id) {\n'+''.join('    case "'+k+'": return $rawfile("covers/'+k+'.webp");\n' for k in sorted(v.stem for v in covers.glob('*.webp')))+'    default: return $media:app_icon;\n  }\n}\n')
print(f"Prepared {len(assets)} canonical optical assets, {len(films)} film records; {sum(a['size'] for a in assets)} native asset bytes.")
