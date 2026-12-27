"""Refresh the static science archive from a checked-out, reviewed public app commit.

Run from the gh-pages checkout: python refresh-science.py /path/to/Argentroom
No rendering, network access or private configurations. Only explicit public data.
"""
import sys,json,subprocess,shutil,hashlib
from pathlib import Path
from collections import Counter
def reviewed_checkout(root):
    if subprocess.check_output(['git','-C',str(root),'status','--porcelain','--untracked-files=no'],text=True).strip():
        raise SystemExit('Use a clean reviewed checkout so links describe the copied data.')
    return subprocess.check_output(['git','-C',str(root),'rev-parse','HEAD'],text=True).strip()
def refresh(root,commit):
    target=Path(__file__).resolve().parent/'science'; target.mkdir(exist_ok=True)
    assets=root/'app/src/main/assets/silverphase'; engine=root/'engine/spektra-core/src/main/assets/spektra'
    (target/'catalog').mkdir(exist_ok=True);(target/'legal').mkdir(exist_ok=True)
    def load(path): return json.loads(path.read_text())
    cat=load(assets/'stock_catalog.json')['stocks']; notes=load(assets/'stock_field_notes.json'); src=load(assets/'curve_sources.json')['profiles']
    paths={p.stem:p for directory in ['profiles','processes'] for p in (engine/directory).glob('*.json')}
    assert {i['id'] for i in cat}=={p.stem for p in (engine/'profiles').glob('*.json')}
    assert {i['id'] for i in cat}==set(notes['entries'])
    assert set(paths)==set(src)
    for key,f in paths.items():
        obj=load(f)
        assert obj['info']['stock']==key or f.parent.name=='processes'
        assert hashlib.sha256(f.read_bytes().replace(b'\r\n',b'\n')).hexdigest()==src[key]['sha256'],key
    for key in ['stock_catalog.json','stock_field_notes.json','curve_sources.json']:shutil.copyfile(assets/key,target/'catalog'/key)
    for directory in ['profiles','processes']:
        old=target/directory
        if old.exists() and {p.name for p in old.glob('*.json')}-{p.name for p in (engine/directory).glob('*.json')}:
            raise SystemExit('Review obsolete files from science/'+directory+' before refreshing; no data was deleted automatically.')
        shutil.copytree(engine/directory,old,dirs_exist_ok=True)
    for n,p in {
       'NOTICE.md':root/'NOTICE.md','LICENSE-GPL-3.0.txt':root/'LICENSE',
       'SPEKTRAFILM_LICENSE.txt':root/'app/src/main/assets/legal/spektrafilm/SPEKTRAFILM_LICENSE.txt',
       'PROFILE-CHANGELOG.txt':root/'app/src/main/assets/legal/spektrafilm/CHANGELOG.txt'
    }.items(): shutil.copyfile(p,target/'legal'/n)
    shutil.copyfile(assets/'package-studies/lc_standard.webp',target/'lc_standard.webp')
    d={'commit':commit,'films':sum(x['stage']=='filming' for x in cat),'printing':sum(x['stage']=='printing' for x in cat),'processes':sorted(p.stem for p in (engine/'processes').glob('*.json')),'counts':dict(Counter(x['stage']+':'+x['type']+':'+x['channelModel'] for x in cat))}
    (target/'snapshot.json').write_text(json.dumps(d,ensure_ascii=False,indent=2)+'\n')
    print(d)
if __name__=='__main__':
    root=Path(sys.argv[1]).resolve()
    refresh(root,reviewed_checkout(root))
