# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual Android-origin recipe with exact creative-WB token edits."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
COMMON=Path(__file__).resolve().parents[1]
parent,out=map(lambda p:Path(p).resolve(),sys.argv[1:])
out.mkdir(exist_ok=False)
binary=out/'wb-writer'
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
def derive(src,name,wb,shadows=25):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([binary,src,sha(b),target,name]).split(b'\n',1)
 assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 original=j['recipe'];changed=q['recipe'];w=changed['creativeWb']
 assert (w['temp'],w['tint'])==wb and not w['balanceToFilmStock'] and changed['camera']['toneShadows']==shadows
 for k in original:
  if k not in ('creativeWb','camera'):assert original[k]==changed[k]
 assert {k:v for k,v in original['creativeWb'].items() if k not in ('temp','tint')}=={k:v for k,v in w.items() if k not in ('temp','tint')}
 assert {k:v for k,v in original['camera'].items() if k!='toneShadows'}=={k:v for k,v in changed['camera'].items() if k!='toneShadows'}
 summary[name]={'sha':sha(child),'sourceSHA':sha(raw),'temperature':wb[0],'tint':wb[1],'shadows':shadows}
 print('PASS',name,summary[name])
 return target
warm=derive(parent,'wb-warm',(35,-20))
derive(warm,'wb-cold',(-35,20))
neutral=derive(warm,'wb-neutral',(0,0));assert neutral.read_bytes()==parent.read_bytes()
derive(warm,'wb-other',(35,-20),-12)
def reject(src,mode):
 b=src.read_bytes();target=out/'never.argentroom'
 p=subprocess.run([binary,src,sha(b),target,mode],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==b
 print('PASS rejected',mode,p.stderr.strip())
reject(warm,'ev')
_,m,raw,j=read(parent)
stock=m.replace(b'"balanceToFilmStock":false',b'"balanceToFilmStock":true')
assert stock!=m
body=b'ARGPROJ\x01'+struct.pack('>I',len(stock))+stock+raw
p=out/'controlled-stock-balance-parent.argentroom';p.write_bytes(body+hashlib.sha256(body).digest())
reject(p,'wb-warm')
(out/'wb-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
