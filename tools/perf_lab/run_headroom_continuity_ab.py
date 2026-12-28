#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build actual baseline/candidate film engines with exact same common object bytes.
Optional real photo is an external licensed 768x512 RGBA input; no photo is bundled.
"""
import argparse, concurrent.futures, hashlib, os, pathlib as P, subprocess as S, csv, math, array
p=argparse.ArgumentParser();p.add_argument('--baseline',type=P.Path,required=True);p.add_argument('--candidate',type=P.Path,required=True);p.add_argument('--out',type=P.Path,required=True);p.add_argument('--jobs',type=int,default=4);p.add_argument('--vulkan',action='store_true');p.add_argument('--photo-rgba',type=P.Path);a=p.parse_args()
b=a.baseline.resolve();c=a.candidate.resolve();o=a.out.resolve();o.mkdir(parents=True,exist_ok=True)
core=P.Path('engine/spektra-core/src/main/cpp');assets=P.Path('engine/spektra-core/src/main/assets/spektra');bc=b/core;cc=c/core
sources=[f for d in ('gpu','kernels','io','model','profiles','runtime','runtime/stages') for f in sorted((cc/d).glob('*.cpp'))]
headers=[f for d in ('gpu','kernels','io','model','profiles','runtime','runtime/stages') for f in sorted((cc/d).glob('*.h'))]+[cc/'spektra.h']
assert all((bc/f.relative_to(cc)).read_bytes()==f.read_bytes() for f in sources+headers),'shared stage changed; cannot share compiled object'
flags=['g++','-std=c++17','-O3','-ffast-math','-fno-finite-math-only','-pthread','-I'+str(cc)]+(['-DSPK_ENABLE_VULKAN=1'] if a.vulkan else [])
def build(f):
 obj=o/str(f.relative_to(cc)).replace('/','_').replace('.cpp','.o');S.run(flags+['-c',str(f),'-o',str(obj)],check=True);return obj
with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:objs=list(pool.map(build,sources))
for label,root in [('old',b),('new',c)]:
 dst=o/label;dst.mkdir(exist_ok=True);obj=o/(label+'-spektra.o');exe=o/(label+'-test')
 own_flags=[('-I'+str(root/core)) if x=='-I'+str(cc) else x for x in flags]
 S.run(own_flags+['-c',str(root/core/'spektra.cpp'),'-o',str(obj)],check=True)
 S.run(flags+[str(cc/'tests/test_headroom_continuity.cpp'),str(obj),*map(str,objs),*(['-lvulkan'] if a.vulkan else []),'-o',str(exe)],check=True)
 with open(dst/'render.log','w') as log:
  S.run([str(exe),str(root/assets),str(dst),str(int(a.vulkan)),*([str(a.photo_rgba.resolve())] if a.photo_rgba else [])],check=True,stdout=log,stderr=S.STDOUT,env={**os.environ,'SPK_NUM_THREADS':'4'})

def load(path):
 data=array.array('f');data.frombytes(path.read_bytes());return data

def exact(a,b,label):
 assert a.read_bytes()==b.read_bytes(),label

def error(a,b):
 x,y=load(a),load(b);assert len(x)==len(y);return max(abs(i-j) for i,j in zip(x,y))
old=o/'old';new=o/'new';files=sorted(new.glob('*.f32'));assert len(files)>=134
with (o/'file-digests.csv').open('w') as fd:
 writer=csv.writer(fd);writer.writerow(['case','bytes','historical_sha256','candidate_sha256'])
 for f in files:
  writer.writerow([f.stem,f.stat().st_size,hashlib.sha256((old/f.name).read_bytes()).hexdigest(),hashlib.sha256(f.read_bytes()).hexdigest()])
protected=equiv=0
for f in files:
 stem=f.stem;legacy=old/f.name
 if stem.endswith(('-off','-quarter','-normal0','-normal4','-normal8','-radius0-ev0','-other-stock')):
  exact(f,legacy,stem+' legacy unchanged');protected+=1
 if stem.endswith('-half'):
  exact(f,old/(stem+'-old.f32'),stem+' same exact effective EV');equiv+=1
 if stem.endswith('-radius0-ev4'):
  exact(f,new/(stem.replace('ev4','ev0')+'.f32'),stem+' disabled radius');equiv+=1
 if stem.endswith('-micro') and not stem.endswith('-radius-micro'):
  z=new/(stem.replace('-micro','-off')+'.f32');n=error(f,z);prev=error(legacy,old/z.name)
  print(stem,'old jump',prev,'new jump',n);assert n<.005,stem+' discontinuity'
 if stem.endswith('-radius-micro'):
  z=new/(stem.replace('-radius-micro','-radius0-ev0')+'.f32');n=error(f,z);prev=error(legacy,old/z.name)
  print(stem,'old radius jump',prev,'new jump',n);assert n<.005,stem+' size discontinuity'
print('real film output protected byte-identical',protected,'effective-EV/disabled-radius exact',equiv,'total cases',len(files))
for path in [old/'render.log',new/'render.log']:
 print(path.read_text().splitlines()[-1]);print('log sha256',hashlib.sha256(path.read_bytes()).hexdigest())
