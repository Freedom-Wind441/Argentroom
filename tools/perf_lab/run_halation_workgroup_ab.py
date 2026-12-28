#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Same actual Vulkan loader/device, shared native objects, selected 256/128 modules.
The 128 leg reduces the actual queried physical limit in a host-only test build.
"""
import argparse, concurrent.futures, hashlib, os, pathlib as P, subprocess as S
p=argparse.ArgumentParser();p.add_argument('--root',type=P.Path,required=True);p.add_argument('--out',type=P.Path,required=True);p.add_argument('--jobs',type=int,default=4);p.add_argument('--include',type=P.Path);p.add_argument('--lib',default='-lvulkan');p.add_argument('--full-gate',action='store_true');a=p.parse_args()
r=a.root.resolve();o=a.out.resolve();o.mkdir(parents=True,exist_ok=True);cc=r/'engine/spektra-core/src/main/cpp';assets=r/'engine/spektra-core/src/main/assets/spektra'
S.run(['python3',str(r/'tools/perf_lab/generate_halation_workgroup.py'),'--check'],check=True)
assert hashlib.sha256((cc/'gpu/halation_scatter_spv.inc').read_bytes()).hexdigest()=='038809fcf3f3c5fba06899eeacf61dd77ce813fc0ca4ab696f7f881a2af9ae0a','qualified 256 binary changed'
flags=['g++','-std=c++17','-O3','-ffast-math','-fno-finite-math-only','-pthread','-DSPK_ENABLE_VULKAN=1','-I'+str(cc)]+(['-I'+str(a.include.resolve())] if a.include else [])
sources=[cc/'spektra.cpp']+[f for d in ('kernels','io','model','profiles','runtime','runtime/stages') for f in sorted((cc/d).glob('*.cpp'))]
def build(f):
 obj=o/str(f.relative_to(cc)).replace('/','_').replace('.cpp','.o');S.run(flags+['-c',str(f),'-o',str(obj)],check=True);return obj
with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:objs=list(pool.map(build,sources))
for group in (256,128):
 dst=o/str(group);dst.mkdir(exist_ok=True);vk=o/('vulkan-'+str(group)+'.o');exe=o/('proof-'+str(group))
 S.run(flags+(['-DSPK_TEST_HALATION_LIMIT_128=1'] if group==128 else [])+['-c',str(cc/'gpu/vulkan_compute.cpp'),'-o',str(vk)],check=True)
 S.run(flags+[str(cc/'gpu/tests/test_halation_workgroup.cpp'),str(vk),*map(str,objs),a.lib,'-o',str(exe)],check=True)
 with open(dst/'run.log','w') as log:S.run([str(exe),str(dst),str(assets),str(group)],check=True,stdout=log,stderr=S.STDOUT)
 print(dst/'run.log');print((dst/'run.log').read_text()[-4800:])
 if a.full_gate and group==128:
  full=o/'full128';S.run(flags+[str(cc/'gpu/tests/test_halation_gpu.cpp'),str(vk),*map(str,objs),a.lib,'-o',str(full)],check=True)
  with open(o/'full128.log','w') as log:S.run([str(full)],check=True,stdout=log,stderr=S.STDOUT)
  s=(o/'full128.log').read_text();assert 'test_halation_gpu: ALL OK' in s and 'engaged=1' in s and 'no Vulkan device engaged' not in s
  print('full existing GPU halation gate: ALL OK')
old=o/'256';new=o/'128';files=sorted(old.glob('*.bin'));assert len(files)==24 and {f.name for f in files}=={f.name for f in new.glob('*.bin')}
size=0
with open(o/'identical.txt','w') as proof:
 for f in files:
  data=f.read_bytes();other=(new/f.name).read_bytes();assert data==other,(f.name,sum(x!=y for x,y in zip(data,other)))
  size+=len(data);print(f.name,len(data),hashlib.sha256(data).hexdigest(),file=proof)
print('actual 256 / 128 output bit-identical:',len(files),'outputs',size,'bytes')
for log in [old/'run.log',new/'run.log']+([o/'full128.log'] if a.full_gate else []):
 s=log.read_text();assert not any(v in s for v in ('Validation Error','VUID-','SYNC-HAZARD-')),log
 # Caller can deliberately run without layers for local first compile, but
 # CI separately requires actual layer insertion in all real render logs.
