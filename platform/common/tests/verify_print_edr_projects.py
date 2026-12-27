# SPDX-License-Identifier: GPL-3.0-or-later
"""Actual old and ordinary Android camera exports; explicit optical EDR roundtrip."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
common=Path(__file__).resolve().parents[1]
old,standard,out=(Path(p).resolve() for p in sys.argv[1:])
out.mkdir(exist_ok=False)
binary=out/'edr-writer'
subprocess.run([sys.executable,common/'generate-project-catalog.py',out/'ARProjectCatalog.inc'],check=True)
subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-fno-fast-math',
 '-I',out,'-I',common/'include','-I',common.parents[1]/'engine/spektra-core/src/main/cpp',
 common/'ARCameraProject.cpp',common/'ARCameraProjectEdits.cpp',common/'ARToneCurve.cpp',common/'ARCameraProjectWriter.cpp',
 common/'tests/camera_writer_test.cpp','-o',binary]+([] if sys.platform=='darwin' else ['-lcrypto']),check=True)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(path):
 b=path.read_bytes();assert b[:8]==b'ARGPROJ\x01'and sha(b[:-32])==b[-32:].hex()
 n=struct.unpack('>I',b[8:12])[0];m=b[12:12+n];raw=b[12+n:-32];j=json.loads(m)
 assert sha(raw)==j['sourceSha256']=='50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6'
 return b,m,raw,j
assert sha(old.read_bytes())=='a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7'
assert sha(standard.read_bytes())=='b127ea35d3cf135cb046c83688b69d9627f9fe1b047963ac16de789f4abf08c6'
assert read(old)[3]['recipe']['print']['extendedDynamicRange'] and not read(standard)[3]['recipe']['print']['extendedDynamicRange']
assert read(old)[2]==read(standard)[2]
summary={}
def derive(src,name,known_film,known_paper,known_edr,known_scan=False):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([binary,src,sha(b),target,name]).split(b'\n',1)
 assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 original=j['recipe'];changed=q['recipe']
 assert changed['filmProfile']==known_film and changed['printProfile']==known_paper and changed['output']['scanFilm']==known_scan
 assert changed['print']['extendedDynamicRange']==known_edr
 for k in original:
  if k not in ('filmProfile','printProfile','output','print'):assert original[k]==changed[k]
 assert {k:v for k,v in original['output'].items() if k!='scanFilm'}=={k:v for k,v in changed['output'].items() if k!='scanFilm'}
 assert {k:v for k,v in original['print'].items() if k!='extendedDynamicRange'}=={k:v for k,v in changed['print'].items() if k!='extendedDynamicRange'}
 if name in ('edr-off','edr-on'):
  expected=m.replace(b'"extendedDynamicRange":true',b'"extendedDynamicRange":false') if name=='edr-off' else m.replace(b'"extendedDynamicRange":false',b'"extendedDynamicRange":true')
  assert d==expected
 summary[name]={'sha':sha(child),'bytes':len(child),'film':known_film,'paper':known_paper,'edr':known_edr,'scan':known_scan}
 print('PASS',name,sha(child),len(child),known_edr)
derive(old,'edr-off','kodak_portra_400','kodak_2383',False)
derive(standard,'edr-on','kodak_portra_400','kodak_2383',True)
derive(old,'edr-switch','kodak_vision3_500t','kodak_2383',True)
derive(standard,'edr-enable-switch','kodak_portra_400','kodak_portra_endura',True)
derive(old,'edr-disable-switch','kodak_vision3_500t','kodak_2383',False)
derive(old,'edr-positive','fujifilm_velvia_100','kodak_2383',True,True)
def reject(src,mode):
 b=src.read_bytes();target=out/'never.argentroom'
 p=subprocess.run([binary,src,sha(b),target,mode],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==b
 print('PASS rejected',mode,p.stderr.strip())
reject(old,'slide') # old client did not actually display EDR
reject(old,'edr-legacy-off') # declared off but no explicit edit
reject(standard,'edr-switch') # declared on but no explicit edit
reject(out/'edr-positive.argentroom','edr-off') # dormant positive path
summary['sourceSHA']=read(old)[3]['sourceSha256']
(out/'edr-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
