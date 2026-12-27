# SPDX-License-Identifier: GPL-3.0-or-later
"""Real Android-origin document; exact point/token/RAW preservation."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
COMMON=Path(__file__).resolve().parents[1]
parent,out=map(lambda p:Path(p).resolve(),sys.argv[1:])
out.mkdir(exist_ok=False)
writer=out/'tone-writer'
subprocess.run([sys.executable,COMMON/'generate-project-catalog.py',out/'ARProjectCatalog.inc'],check=True)
subprocess.run([os.environ.get('CXX','c++'),'-std=c++17','-Wall','-Wextra','-Werror','-O2','-fno-fast-math',
 '-I',out,'-I',COMMON/'include','-I',COMMON.parents[1]/'engine/spektra-core/src/main/cpp',
 COMMON/'ARCameraProject.cpp',COMMON/'ARCameraProjectEdits.cpp',COMMON/'ARToneCurve.cpp',COMMON/'ARDevelopment.cpp',COMMON/'ARCameraProjectWriter.cpp',
 COMMON/'tests/camera_writer_test.cpp','-o',writer]+([] if sys.platform=='darwin' else ['-lcrypto']),check=True)
def sha(b):return hashlib.sha256(b).hexdigest()
def f32(v):return struct.unpack('f',struct.pack('f',v))[0]
def read(path):
 b=path.read_bytes();assert b[:8]==b'ARGPROJ\x01'and sha(b[:-32])==b[-32:].hex()
 n=struct.unpack('>I',b[8:12])[0];m=b[12:12+n];raw=b[12+n:-32];j=json.loads(m)
 assert sha(raw)==j['sourceSha256']=='50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6'
 return b,m,raw,j
assert sha(parent.read_bytes())=='a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7'
summary={}
channels=dict(master=[.04,.17,.81,.98],red=[0,.36,.66,1],green=[.02,.27,.74,.97],blue=[0,.2,.8,1])
points={k:[[f32(x),f32(y)]for x,y in zip([0,.3,.7,1],v)] for k,v in channels.items()}
def derive(src,name,active,cp,contrast,sat,shadows=25):
 b,m,raw,j=read(src);target=out/(name+'.argentroom')
 result=subprocess.check_output([writer,src,sha(b),target,name.split('-parent')[0]]).split(b'\n',1)
 assert result[1]==m
 child,d,payload,q=read(target)
 assert payload==raw and src.read_bytes()==b
 assert {k:v for k,v in j.items() if k!='recipe'}=={k:v for k,v in q.items() if k!='recipe'}
 old,new=j['recipe'],q['recipe']
 t=new['toneCurve'];g=new['grade']
 assert t['active']==active and g['contrast']==contrast and g['saturation']==sat
 for k,v in cp.items():assert [[f32(x),f32(y)]for x,y in t[k]]==v,(k,t[k],v)
 assert new['camera']['toneShadows']==shadows
 for k in old:
  if k not in ('toneCurve','grade','camera'):assert old[k]==new[k]
 for k in old['toneCurve']:
  if k not in ('active',*channels):assert old['toneCurve'][k]==t[k]
 assert {k:v for k,v in old['grade'].items() if k not in ('contrast','saturation')}=={k:v for k,v in g.items() if k not in ('contrast','saturation')}
 assert {k:v for k,v in old['camera'].items() if k!='toneShadows'}=={k:v for k,v in new['camera'].items() if k!='toneShadows'}
 summary[name]={'sha':sha(child),'sourceSHA':sha(raw),'active':active,'contrast':contrast,'saturation':sat,'shadows':shadows,'points':cp}
 print('PASS',name,summary[name]['sha'])
 return target
mixed=derive(parent,'tone-mixed',True,points,35.5,28)
dormant=derive(mixed,'tone-dormant',False,points,35.5,28)
derive(mixed,'tone-neutral',False,{k:[]for k in channels},0,28)
derive(mixed,'tone-other',True,points,35.5,28,-12)
def make(name,manifest,raw):
 body=b'ARGPROJ\x01'+struct.pack('>I',len(manifest))+manifest+raw
 p=out/(name+'.argentroom');p.write_bytes(body+hashlib.sha256(body).digest());return p
_,m,raw,j=read(parent)
extra=b'"toneCurve":{"unknownCalibration":3.500e+02,"active":false,'
unknown=m.replace(b'"toneCurve":{"active":false,',extra)
assert unknown!=m
foreign=make('controlled-unknown-parent',unknown,raw)
child=derive(foreign,'tone-mixed-parent',True,points,35.5,28)
assert b'"unknownCalibration":3.500e+02' in read(child)[1]
bad=m.replace(b'"toneCurve":{"active":false,"master":[]',b'"toneCurve":{"active":true,"master":[[0,0],[0.8,0.4],[0.4,0.9],[1,1]]')
assert bad!=m
badparent=make('controlled-invalid-parent',bad,raw)
def reject(src,mode):
 original=src.read_bytes();target=out/('reject-'+mode+'.argentroom')
 p=subprocess.run([writer,src,sha(original),target,mode],capture_output=True,text=True)
 assert p.returncode==1 and not target.exists() and src.read_bytes()==original,(mode,p.returncode,p.stderr)
 print('PASS rejected',mode,p.stderr.strip())
reject(mixed,'ev') # old native projection has no representation
reject(mixed,'tone-invalid')
reject(badparent,'tone-mixed')
reject(badparent,'grade-mixed')
reject(badparent,'tone-other')
(out/'tone-fixtures-evidence.json').write_text(json.dumps(summary,indent=2))
