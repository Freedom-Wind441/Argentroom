#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build once, compare actual Vulkan backend with fixed workgroup parent.
The test backend only lowers the real driver's budget; normal backend has no
such test symbols. Existing Shipping GPU gates reuse the same compiled objects.
"""
import argparse
import concurrent.futures
import hashlib
import pathlib as P
import subprocess as S

p = argparse.ArgumentParser()
p.add_argument('--baseline', type=P.Path, required=True)
p.add_argument('--candidate', type=P.Path, required=True)
p.add_argument('--out', type=P.Path, required=True)
p.add_argument('--jobs', type=int, default=4)
p.add_argument('--include', type=P.Path)
p.add_argument('--lib', default='-lvulkan')
p.add_argument('--full-gates', action='store_true')
a = p.parse_args()
r = a.candidate.resolve()
base = a.baseline.resolve()
o = a.out.resolve()
o.mkdir(parents=True, exist_ok=True)
cc = r/'engine/spektra-core/src/main/cpp'
bcc = base/'engine/spektra-core/src/main/cpp'
asset = r/'engine/spektra-core/src/main/assets/spektra'
flags = ['g++','-std=c++17','-O3','-ffast-math','-fno-finite-math-only','-pthread','-DSPK_ENABLE_VULKAN=1', '-I'+str(cc), '-I'+str(r/'tools/parity')]
if a.include:
    flags += ['-I'+str(a.include.resolve())]

sources = [cc/'spektra.cpp'] + [f for d in ('kernels','io','model','profiles','runtime','runtime/stages') for f in sorted((cc/d).glob('*.cpp'))]
# All common production objects really must be identical sources; the Vulkan
# implementation/header is the only modified engine translation unit.
for f in sources:
    assert f.read_bytes() == (bcc/f.relative_to(cc)).read_bytes(), f

def build(f):
    obj = o/str(f.relative_to(cc)).replace('/','_').replace('.cpp','.o')
    S.run(flags+['-c',str(f),'-o',str(obj)],check=True)
    return obj

with concurrent.futures.ThreadPoolExecutor(max_workers=a.jobs) as pool:
    objs = list(pool.map(build,sources))

def link(source, vk, name, extra=()):
    exe = o/name
    S.run(flags+list(extra)+[str(source),str(vk),*map(str,objs),a.lib,'-o',str(exe)],check=True)
    return exe

def execute(exe, args, log, marker):
    with open(log,'w') as f:
        S.run([str(exe),*map(str,args)],check=True,stdout=f,stderr=S.STDOUT)
    t = log.read_text()
    assert marker in t, (log,marker)
    assert any(x in t for x in ('Insert instance layer','Inserted instance layer','Inserted device layer','Insert device layer')) and 'VK_LAYER_KHRONOS_validation' in t, log
    assert not any(x in t for x in ('Validation Error','VUID-','SYNC-HAZARD-')),log
    print(log,marker)
    return t

for name, src, extra in [('baseline',bcc,()),('candidate',cc,()),('bounded',cc,('-DSPK_TEST_DRIVER_HEAP_LIMIT=1',))]:
    vk = o/('vulkan-'+name+'.o')
    backend_flags = flags[:1] + ['-I'+str(src)] + flags[1:]
    S.run(backend_flags+list(extra)+['-c',str(src/'gpu/vulkan_compute.cpp'),'-o',str(vk)],check=True)
    if name == 'candidate':
        syms = S.check_output(['nm','-C',str(vk)],text=True)
        assert 'set_test_driver_heap_limit' not in syms and 'test_driver_heap_state' not in syms
        assert 'vkGetPhysicalDeviceMemoryProperties2' not in S.check_output(['nm','-u',str(vk)],text=True), 'static loader API dependency'
    if name != 'bounded':
        exe = link(cc/'gpu/tests/test_halation_workgroup.cpp',vk,'proof-'+name)
        dst = o/name
        dst.mkdir(exist_ok=True)
        s = execute(exe,[dst,asset,0],dst/'run.log','test_halation_workgroup: ALL OK')
        assert 'actual_group=256' in s or 'actual_group=128' in s
    else:
        exe = link(r/'tools/perf_lab/test_driver_heap_budget.cpp',vk,'heap-budget-test',extra)
        s = execute(exe,[],o/'heap-budget-test.log','driver heap budget: ALL OK')
        print('\n'.join(line for line in s.splitlines() if 'actual_valid_heaps=' in line or 'actual bounded bands=' in line))

files = sorted((o/'baseline').glob('*.bin'))
assert len(files) == 24 and {f.name for f in files} == {f.name for f in (o/'candidate').glob('*.bin')}
size = 0
with open(o/'identical.txt','w') as proof:
    for f in files:
        data = f.read_bytes()
        assert data == (o/'candidate'/f.name).read_bytes(), f
        size += len(data)
        print(f.name,len(data),hashlib.sha256(data).hexdigest(),file=proof)
print('actual old/new normal Vulkan output bit-identical:',len(files),'outputs',size,'bytes')

if a.full_gates:
    # Shared allocator is exercised by all production-path GPU gate classes.
    # No additional recompilation of the rendering engine and no test clamp.
    vk = o/'vulkan-candidate.o'
    gates = [
        ('gpu/tests/test_pointwise_chain.cpp','vulkan_available=1',[]),
        ('gpu/tests/test_halation_gpu.cpp','engaged=1',[]),
        ('gpu/tests/test_grain_gpu.cpp','engaged=1',[]),
        ('gpu/tests/test_fft_convolve_gpu.cpp','engaged=1',[]),
        ('gpu/tests/test_filming_stage_gpu.cpp','engaged=1',[]),
        ('gpu/tests/test_contrast_mask_gpu.cpp','engaged=1',[asset]),
        ('gpu/tests/test_colour_print_gpu.cpp','engaged=1',[asset]),
        ('tests/test_band_seam_sweep.cpp','engaged=1',[asset])]
    for path,engaged,args in gates:
        name = P.Path(path).stem
        exe = link(cc/path,vk,name)
        log = execute(exe,args,o/(name+'.log'),name+': ALL OK')
        assert engaged in log, name
    print('all actual unchanged Shipping GPU gates: ALL OK')
