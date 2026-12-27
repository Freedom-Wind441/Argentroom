# SPDX-License-Identifier: GPL-3.0-or-later
"""Real Android-produced ordinary project -> supported native material edits -> Android importer."""
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys

COMMON=Path(__file__).resolve().parents[1]
root=Path(sys.argv[1]).resolve()
edr_parent=Path(sys.argv[2]).resolve()
parent=root/'standard-materials.argentroom'
out=root/'derived'
out.mkdir()
binary=root/'material-writer'
subprocess.run([sys.executable,COMMON/'generate-project-catalog.py',root/'ARProjectCatalog.inc'],check=True)
subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-fno-fast-math',
    '-I',root,'-I',COMMON/'include','-I',COMMON.parents[1]/'engine/spektra-core/src/main/cpp',
    COMMON/'ARCameraProject.cpp',COMMON/'ARCameraProjectWriter.cpp',COMMON/'ARCameraProjectEdits.cpp',COMMON/'ARToneCurve.cpp',
    COMMON/'tests/camera_writer_test.cpp','-o',binary]+([] if sys.platform=='darwin' else ['-lcrypto']),check=True)

def digest(b):return hashlib.sha256(b).hexdigest()
def unpack(b):
    assert b[:8]==b'ARGPROJ\x01' and digest(b[:-32])==b[-32:].hex()
    n=struct.unpack('>I',b[8:12])[0];header,payload=b[12:12+n],b[12+n:-32]
    m=json.loads(header)
    assert m['sourceBytes']==len(payload) and m['sourceSha256']==digest(payload)
    return header,payload,m
def pack(doc,raw):
    data=b'ARGPROJ\x01'+struct.pack('>I',len(doc))+doc+raw
    return data+hashlib.sha256(data).digest()
def encode(x):return json.dumps(x,separators=(',',':'),ensure_ascii=False).encode()
body=parent.read_bytes()
raw_header,raw,baseline=unpack(body)
r=baseline['recipe']
assert baseline['sourceSha256']=='50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6'
assert r['filmProfile']=='kodak_portra_400' and r['printProfile']=='kodak_2383'
assert r['print']['extendedDynamicRange'] is False and not r['output']['digitalIntermediate'] and not r['output']['scanFilm']
assert not r['camera']['filmEdge']['active']
assert r==json.loads((root/'standard-android-recipe.json').read_text())
print('PASS actual Android standard producer',digest(body),len(body),'source',digest(raw))

def derive(name, mode, src=parent):
    target=out/(name+'.argentroom');old=src.read_bytes();old_doc,x,m=unpack(old)
    stdout=subprocess.check_output([binary,src,digest(old),target,mode])
    meta,retained=stdout.split(b'\n',1)
    dst=target.read_bytes();doc,y,n=unpack(dst)
    assert retained==old_doc and x==y and src.read_bytes()==old
    assert {k:v for k,v in m.items() if k!='recipe'}=={k:v for k,v in n.items() if k!='recipe'}
    assert meta.decode().split()==[digest(old),digest(x),str(len(x)),digest(dst),dst[-32:].hex(),str(len(dst))]
    (out/(name+'.json')).write_bytes(doc)
    print('PASS',name,digest(dst),len(dst))
    return n['recipe']

slide=derive('slide','slide')
negative=derive('negative','negative')
silver=derive('silver','silver')
paper=derive('paper','paper')
frame=derive('frame','frame')
frameoff=derive('frameoff','frameoff',out/'frame.argentroom')
back=derive('slide-to-negative','portra',out/'slide.argentroom')
for result,film,paperid,scan in [
    (slide,'fujifilm_velvia_100','kodak_2383',True),
    (negative,'kodak_vision3_500t','fujifilm_crystal_archive_typeii',False),
    (silver,'kodak_tri_x_400','ilford_multigrade_iv_rc',False),
    (paper,'kodak_portra_400','kodak_portra_endura',False),
    (frame,'kodak_portra_400','kodak_2383',False),
    (frameoff,'kodak_portra_400','kodak_2383',False),
    (back,'kodak_portra_400','kodak_portra_endura',False)]:
    assert result['filmProfile']==film and result['printProfile']==paperid
    assert result['output']['scanFilm']==scan and not result['output']['digitalIntermediate']
    for k in r:
        if k not in ('filmProfile','printProfile','output','camera'): assert result[k]==r[k]
    assert {k:v for k,v in result['output'].items() if k!='scanFilm'}=={k:v for k,v in r['output'].items() if k!='scanFilm'}
    assert {k:v for k,v in result['camera'].items() if k!='filmEdge'}=={k:v for k,v in r['camera'].items() if k!='filmEdge'}
e=frame['camera']['filmEdge']
assert e['active'] and e['format']=='120_645' and e['preserveComposition'] and e['fog']==.6 and e['leaks']==.35
assert {k:v for k,v in e.items() if k not in ('active','format','preserveComposition','fog','leaks')}=={k:v for k,v in r['camera']['filmEdge'].items() if k not in ('active','format','preserveComposition','fog','leaks')}
assert frameoff['camera']['filmEdge']==dict(e,active=False)

# Explicit familiar display look departure must not leave the LC transform
# active over a different stock. Unknown tokens along the way remain exact.
unknown=b'"unmappedFuture":{"exposureCompensationEv":99,"large":9007199254740993,"ratio":1.234567890123456789e-4,"text":"\\u6697\\u623f"},'
lc_doc=raw_header.replace(b'"grade":{',b'"grade":{"displayLook":"filmic.lc_standard.219e3035",'+unknown,1)
assert json.loads(lc_doc)['recipe']['grade']['displayLook']=='filmic.lc_standard.219e3035'
lc_src=root/'lc-parent.argentroom';lc_src.write_bytes(pack(lc_doc,raw))
lc=derive('lc-exit','slide',lc_src)
assert lc['grade']['displayLook']=='' and unknown in (out/'lc-exit.json').read_bytes()
assert lc['grade']['unmappedFuture']['large']==9007199254740993

# Each controlled old recipe variation uses the same authentic source; these
# are explicit compatibility tests, not newly captured photographs.
def variant(name,edit):
    m=json.loads(raw_header);edit(m['recipe']);p=root/(name+'.argentroom');p.write_bytes(pack(encode(m),raw));return p
def refuse(name,mode,src=parent):
    dest=out/'must-not-exist.argentroom';original=src.read_bytes()
    run=subprocess.run([binary,src,digest(original),dest,mode],capture_output=True,text=True)
    assert run.returncode==1 and not dest.exists() and src.read_bytes()==original
    assert not list(out.glob('*.part-*'))
    print('PASS unsupported',name,run.stderr.strip())
refuse('actual original with EDR','slide',edr_parent)
refuse('silver/color mismatch','silverbad')
refuse('colour on graded silver','colouronsilver')
refuse('silver grain not projected','silver',variant('silver-grain',lambda q:q['grain'].update(active=True)))
refuse('custom grade filtration','paper',variant('filtration',lambda q:q['enlarger'].update(yFilterShift=14)))
refuse('unknown film','unknownfilm')
refuse('paper as film','wrongstage')
refuse('bad frame','framebad')
refuse('negative direct scan','slide',variant('scan',lambda q:q['output'].update(scanFilm=True)))
refuse('digital intermediate','paper',variant('di',lambda q:q['output'].update(digitalIntermediate=True)))
refuse('custom development','slide',variant('dev',lambda q:q.update(filmDevelopmentSeconds=45)))
refuse('nonstandard paper grade','silver',variant('grade',lambda q:q['enlarger'].update(paperGrade='4')))
refuse('film-target correction not projected','slide',variant('wb',lambda q:q['creativeWb'].update(balanceToFilmStock=True)))
refuse('unknown display look','slide',variant('unknown-look',lambda q:q['grade'].update(displayLook='unknown')))
refuse('old LC paper only','paper',lc_src)
refuse('legacy crop film rebate','frame',variant('fixed-gate',lambda q:q['camera']['filmEdge'].update(active=True,preserveComposition=False)))
refuse('custom strip carrier','frame',variant('carrier',lambda q:q['camera']['filmEdge'].update(carrier='metal')))
refuse('unmapped edge date','frame',variant('stamp',lambda q:q['camera']['filmEdge'].update(dateActive=True,dateWithData=True)))
assert parent.read_bytes()==body
print('PASS original exact and all independent child source digests')
