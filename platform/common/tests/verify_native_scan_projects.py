# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual Android-produced original -> native process edits -> real Android importer."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
COMMON=Path(__file__).resolve().parents[1]
parent,out=map(lambda p:Path(p).resolve(),sys.argv[1:])
out.mkdir(exist_ok=False)
binary=out/'scan-writer'
subprocess.run([sys.executable,COMMON/'generate-project-catalog.py',out/'ARProjectCatalog.inc'],check=True)
subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-fno-fast-math',
 '-I',out,'-I',COMMON/'include','-I',COMMON.parents[1]/'engine/spektra-core/src/main/cpp',
 COMMON/'ARCameraProject.cpp',COMMON/'ARCameraProjectEdits.cpp',COMMON/'ARToneCurve.cpp',COMMON/'ARDevelopment.cpp',COMMON/'ARCameraProjectWriter.cpp',
 COMMON/'tests/camera_writer_test.cpp','-o',binary]+([] if sys.platform=='darwin' else ['-lcrypto']),check=True)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(path):
 b=path.read_bytes();assert b[:8]==b'ARGPROJ\x01'and sha(b[:-32])==b[-32:].hex()
 n=struct.unpack('>I',b[8:12])[0];m=b[12:12+n];raw=b[12+n:-32];j=json.loads(m)
 assert sha(raw)==j['sourceSha256']=='50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6'
 return b,m,raw,j
assert sha(parent.read_bytes())=='a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7'
summary={}
def derive(src,name,scan,di,blue,film='kodak_portra_400',frame=False):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([binary,src,sha(b),target,name]).split(b'\n',1)
 assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 original=j['recipe'];changed=q['recipe'];o=changed['output']
 assert (o['scanFilm'],o['digitalIntermediate'],o['diBlue'])==(scan,di,blue)
 assert changed['filmProfile']==film
 assert changed['print']['extendedDynamicRange'] is True
 for k in original:
  if k not in ('filmProfile','printProfile','output','input','camera'):assert original[k]==changed[k]
 assert {k:v for k,v in original['output'].items() if k not in ('scanFilm','digitalIntermediate','diBlue')}=={k:v for k,v in o.items() if k not in ('scanFilm','digitalIntermediate','diBlue')}
 if frame:
  assert changed['camera']['filmEdge']['active'] and changed['camera']['filmEdge']['preserveComposition'] and changed['camera']['filmEdge']['format']=='135'
  assert changed['input']['crop'] and changed['input']['cropSize']==[.55,.4]
 else:
  assert changed['camera']==original['camera'] and changed['input']==original['input']
 summary[name]={'sha':sha(child),'sourceSHA':sha(raw),'scan':scan,'di':di,'blue':blue,'film':film,'paper':changed['printProfile'],'frame':frame}
 print('PASS',name,summary[name])
 return target
scan=derive(parent,'route-scan',True,False,False)
di=derive(parent,'route-di',False,True,False)
blue=derive(di,'route-blue',False,True,True)
frame=derive(di,'route-di-frame',False,True,False,frame=True)
derive(blue,'route-di-film',False,True,True,'kodak_vision3_500t')
# Controlled historical fixture: the effective direct scan has a dormant DI
# flag. Never call this an independently captured Android image/project.
_,manifest,raw,_=read(blue)
dormant=manifest.replace(b'"scanFilm":false',b'"scanFilm":true')
assert dormant!=manifest
body=b'ARGPROJ\x01'+struct.pack('>I',len(dormant))+dormant+raw
dormant_path=out/'controlled-dormant-parent.argentroom';dormant_path.write_bytes(body+hashlib.sha256(body).digest())
derive(dormant_path,'route-scan-film',True,True,True,'kodak_vision3_500t')
positive=derive(blue,'route-positive',True,False,True,'fujifilm_velvia_100')
derive(positive,'route-back-negative',False,False,True)
derive(blue,'route-back-print',False,False,True)
def reject(src,name):
 b=src.read_bytes();target=out/'never.argentroom'
 p=subprocess.run([binary,src,sha(b),target,name],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==b
 print('PASS rejected',name,p.stderr.strip())
reject(di,'route-wrong-native')
reject(di,'route-print-legacy')
reject(di,'paper')
reject(scan,'route-blue')
reject(scan,'edr-off')
reject(positive,'route-di')
(out/'scan-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
