# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual Android-origin recipe with exact creative-grade token edits."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
COMMON=Path(__file__).resolve().parents[1]
parent,lc,out=map(lambda p:Path(p).resolve(),sys.argv[1:])
out.mkdir(exist_ok=False)
binary=out/'grade-writer'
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
def derive(src,name,grade,shadows=25):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([binary,src,sha(b),target,name]).split(b'\n',1)
 assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 original=j['recipe'];changed=q['recipe'];g=changed['grade']
 assert (g['saturation'],g['vibrance'],g['gamutCompress'])==grade and changed['camera']['toneShadows']==shadows
 for k in original:
  if k not in ('grade','camera'):assert original[k]==changed[k]
 assert {k:v for k,v in original['grade'].items() if k not in ('saturation','vibrance','gamutCompress')}=={k:v for k,v in g.items() if k not in ('saturation','vibrance','gamutCompress')}
 assert {k:v for k,v in original['camera'].items() if k!='toneShadows'}=={k:v for k,v in changed['camera'].items() if k!='toneShadows'}
 summary[name]={'sha':sha(child),'sourceSHA':sha(raw),'saturation':grade[0],'vibrance':grade[1],'gamut':grade[2],'shadows':shadows}
 print('PASS',name,summary[name])
 return target
mixed=derive(parent,'grade-mixed',(28,-19,53))
derive(mixed,'grade-muted',(-45,32,18))
neutral=derive(mixed,'grade-neutral',(0,0,0));assert neutral.read_bytes()==parent.read_bytes()
derive(mixed,'grade-other',(28,-19,53),-12)
def reject(src,mode):
 b=src.read_bytes();target=out/'never.argentroom'
 p=subprocess.run([binary,src,sha(b),target,mode],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==b
 print('PASS rejected',mode,p.stderr.strip())
reject(mixed,'ev') # formerly saved local recipe did not represent the grade
reject(lc,'grade-mixed') # legacy LC is not this creative colour algorithm
_,m,raw,j=read(parent)
curve=m.replace(b'"toneCurve":{"active":false,"master":[]',b'"toneCurve":{"active":true,"master":[[0,0],[0.5,0.7],[1,1]]')
assert curve!=m
body=b'ARGPROJ\x01'+struct.pack('>I',len(curve))+curve+raw
p=out/'controlled-curve-parent.argentroom';p.write_bytes(body+hashlib.sha256(body).digest())
reject(p,'grade-mixed') # active unmapped curve is not silently called identical
(out/'grade-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
