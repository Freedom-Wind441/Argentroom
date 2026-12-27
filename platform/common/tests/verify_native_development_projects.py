# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual Android original plus existing licensed discrete processing columns."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
COMMON=Path(__file__).resolve().parents[1]
parent,out=map(lambda p:Path(p).resolve(),sys.argv[1:])
out.mkdir(exist_ok=False)
writer=out/'development-writer'
subprocess.run([sys.executable,COMMON/'generate-project-catalog.py',out/'ARProjectCatalog.inc'],check=True)
subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-fno-fast-math',
 '-I',out,'-I',COMMON/'include','-I',COMMON.parents[1]/'engine/spektra-core/src/main/cpp',
 COMMON/'ARCameraProject.cpp',COMMON/'ARCameraProjectEdits.cpp',COMMON/'ARToneCurve.cpp',COMMON/'ARDevelopment.cpp',COMMON/'ARCameraProjectWriter.cpp',
 COMMON/'tests/camera_writer_test.cpp','-o',writer]+([] if sys.platform=='darwin' else ['-lcrypto']),check=True)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(path):
 b=path.read_bytes();assert b[:8]==b'ARGPROJ\x01'and sha(b[:-32])==b[-32:].hex()
 n=struct.unpack('>I',b[8:12])[0];m=b[12:12+n];raw=b[12+n:-32];j=json.loads(m)
 assert sha(raw)==j['sourceSha256']=='50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6'
 return b,m,raw,j
assert sha(parent.read_bytes())=='a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7'
summary={}
lab=('lab_double_x','lab_print_2302')
portra=('kodak_portra_400','kodak_2383')
def derive(src,name,materials,filmTime,printTime,di=False):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([writer,src,sha(b),target,name]).split(b'\n',1);assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 old,new=j['recipe'],q['recipe']
 assert (new['filmProfile'],new['printProfile'])==materials
 assert new.get('filmDevelopmentSeconds',0)==filmTime and new.get('printDevelopmentSeconds',0)==printTime
 assert new['output']['digitalIntermediate']==di and not new['output']['scanFilm']
 for k in old:
  if k not in ('filmProfile','printProfile','filmDevelopmentSeconds','printDevelopmentSeconds','output'):assert old[k]==new[k],k
 assert {k:v for k,v in old['output'].items() if k not in ('scanFilm','digitalIntermediate')}=={k:v for k,v in new['output'].items() if k not in ('scanFilm','digitalIntermediate')}
 summary[name]={'sha':sha(child),'sourceSHA':sha(raw),'film':materials[0],'paper':materials[1],'filmTime':filmTime,'printTime':printTime,'di':di}
 print('PASS',name,summary[name]['sha'])
 return target
a=derive(parent,'development-lab',lab,0,0)
b=derive(a,'development-short',lab,240,120)
derive(b,'development-long',lab,720,540)
derive(b,'development-standard',lab,0,0)
derive(a,'development-print-only',lab,0,210)
derive(b,'development-di',lab,240,120,True)
dormant=derive(b,'development-dormant',portra,240,120)
derive(dormant,'development-reactivate',lab,240,120)
def reject(src,mode):
 original=src.read_bytes();target=out/('reject-'+mode+'.argentroom')
 p=subprocess.run([writer,src,sha(original),target,mode],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==original,(mode,p.returncode,p.stderr)
 print('PASS rejected',mode,p.stderr.strip())
reject(b,'ev')
reject(b,'development-invalid')
reject(dormant,'development-legacy')
_,m,raw,_=read(b)
bad=m.replace(b'"filmDevelopmentSeconds":240',b'"filmDevelopmentSeconds":241')
assert bad!=m
def make(name,manifest,raw):
 body=b'ARGPROJ\x01'+struct.pack('>I',len(manifest))+manifest+raw
 p=out/(name+'.argentroom');p.write_bytes(body+hashlib.sha256(body).digest());return p
malformed=make('controlled-unmapped-time',bad,raw)
reject(malformed,'development-long')
reject(malformed,'tone-other')
grain=m.replace(b'"grain":{"active":false',b'"grain":{"active":true')
assert grain!=m
grainParent=make('controlled-grain-time',grain,raw)
reject(grainParent,'development-standard')
(out/'development-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
