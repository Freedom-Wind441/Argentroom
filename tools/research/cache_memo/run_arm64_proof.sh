#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# No release/signing/NDK permissions; Linux AArch64 native research only.
set -euo pipefail
: "${MEMO_PROOF_WORK:?fresh proof directory}"
test "$(uname -m)" = 'aarch64'
ROOT="$(git rev-parse --show-toplevel)"; cd "$ROOT"
CORE="$ROOT/engine/spektra-core/src/main/cpp"; ASSETS="$CORE/../assets/spektra"
E="$MEMO_PROOF_WORK"; mkdir -p "$E"/{build,proof,outputs}
P="$ROOT/tools/research/cache_memo"
base=https://raw.githubusercontent.com/Cyan4973/xxHash/e626a72bc2321cd320e953a0ccf1584cad60f363
curl -fsSL --max-time 120 "$base/xxhash.h" -o "$E/xxhash.h"
curl -fsSL --max-time 60 "$base/LICENSE" -o "$E/xxhash-LICENSE"
printf '%s  %s\n' 17973c0dc49d9854ca26caa191f0e12f7a424b68858d9a78de3860d959d85e4b "$E/xxhash.h" | sha256sum -c -
printf '%s  %s\n' 6ffedbc0f7878612d2b23589f1ff2ab15633e1df7963a5d9fc750ec5500c7e7a "$E/xxhash-LICENSE" | sha256sum -c -
cp "$E/xxhash-LICENSE" "$E/proof/"
# 0.8.3 GCC AArch64 has a real unaligned vector-pointer UB, reproduced by
# the preceding proof and reported upstream at https://github.com/Cyan4973/xxHash/issues/1198
# (PR #1199 remains unmerged). For this isolated experiment use the existing
# 0.8.3 Clang/other compiler safe byte-vector intrinsic on GCC too. Do not
# weaken sanitizers, rely on target alignment, or change the digest algorithm.
cp "$E/xxhash.h" "$E/xxhash.original.h"
python3 - "$E/xxhash.h" <<'PYSAFE'
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_bytes()
old=b'return *(xxh_aliasing_uint64x2_t const *)ptr;'
new=b'return vreinterpretq_u64_u8(vld1q_u8((uint8_t const*)ptr));'
assert s.count(old)==1
p.write_bytes(s.replace(old,new))
PYSAFE
printf '%s  %s\n' 285d761ab8c9c7105c253def887cd0684a82879bd1d97ad2dbf6925347e87804 "$E/xxhash.h" | sha256sum -c -
sha256sum "$E/xxhash.original.h" "$E/xxhash.h" | tee "$E/proof/header.sha256"
diff -u --label xxhash-0.8.3/xxhash.h --label local-defined-load/xxhash.h "$E/xxhash.original.h" "$E/xxhash.h" > "$E/proof/header-local-adjustment.patch" || test "$?" = 1

echo 'Independent existing synthetic input repeated from existing 64x64 ProPhoto parity fixture; not a physical ARM camera.' | tee "$E/proof/scope.txt"
python3 - "$CORE/tests/scan_portra_input_rgb.f64" "$E/input.f32" <<'PY'
import struct,sys,hashlib
b=open(sys.argv[1],'rb').read();assert len(b)==64*64*3*8
values=struct.unpack('<'+'d'*(64*64*3),b)
with open(sys.argv[2],'wb') as out:
    for y in range(1024):
        row=list(values[(y%64)*64*3:(y%64+1)*64*3])*24
        # Known midtone in the middle of this synthetic-only test image.
        if y==512:
            row[332*3:332*3+3]=[.35,.4,.45]
        out.write(struct.pack('<'+'f'*len(row),*row))
print('source fixture',hashlib.sha256(b).hexdigest())
PY
sha256sum "$E/input.f32" | tee "$E/proof/input.sha256"
# Compare the unmodified actual predecessor, not a refactored approximation.
base_commit=6cd7522f5ccdaf6beb61365a4a3abf5d9f36a146
git merge-base --is-ancestor "$base_commit" HEAD
git show "$base_commit:engine/spektra-core/src/main/cpp/spektra.cpp" > "$E/original-spektra.cpp"
python3 - "$CORE" "$E" <<'PY'
import concurrent.futures,pathlib,subprocess,sys
core=pathlib.Path(sys.argv[1]);e=pathlib.Path(sys.argv[2]);out=e/'build'
sources=[]
for sub in ('gpu','kernels','io','model','profiles','runtime','runtime/stages'):
    sources.extend(sorted((core/sub).glob('*.cpp')))
args=['g++','-std=c++17','-O2','-pthread','-I'+str(core)]
def build(src):
    obj=out/(str(src.relative_to(core)).replace('/','_')+'.o')
    subprocess.run(args+['-c',str(src),'-o',str(obj)],check=True)
    return str(obj)
with concurrent.futures.ThreadPoolExecutor(max_workers=3) as ex:
    objs=list(ex.map(build,sources))
for name,src,flags in [('original',e/'original-spektra.cpp',[]),
                       ('xxh128',core/'spektra.cpp',['-DSPK_RESEARCH_MEMO_XXH128','-I'+str(e)])]:
    obj=out/(name+'-spektra.o')
    subprocess.run(args+flags+['-c',str(src),'-o',str(obj)],check=True)
    subprocess.run(['ar','rcs',str(out/(name+'.a')),str(obj),*objs],check=True)
    print('built',name,len(objs)+1,flush=True)
PY
g++ --version | tee "$E/proof/compiler.txt"
for v in original xxh128; do
    flags=();if [[ "$v" == xxh128 ]];then flags=(-DSPK_RESEARCH_MEMO_XXH128 -I"$E");fi
    g++ -std=c++17 -O2 -pthread -I"$CORE" "${flags[@]}" "$P/hash_bench.cpp" -o "$E/$v-hash"
    "$E/$v-hash" "$E/input.f32" | tee "$E/proof/$v-hash.log"
    g++ -std=c++17 -O2 -pthread -I"$CORE" "$P/optical_bench.cpp" "$E/build/$v.a" -o "$E/$v-optical"
    g++ -std=c++17 -O2 -pthread -I"$CORE" "$CORE/tests/test_density_memo_leases.cpp" "$E/build/$v.a" -o "$E/$v-leases"
    SPK_NUM_THREADS=4 "$E/$v-leases" "$ASSETS" | tee "$E/proof/$v-leases.log"
    g++ -std=c++17 -O2 -pthread -I"$CORE" -I"$ROOT/tools/parity" "$CORE/tests/test_simulate_e2e.cpp" "$E/build/$v.a" -o "$E/$v-e2e"
    SPK_NUM_THREADS=4 "$E/$v-e2e" "$ASSETS" "$ROOT/tools/parity/goldens/scan_portra" "$CORE/tests/scan_portra_input_rgb.f64" "$ROOT/tools/parity/goldens" | tee "$E/proof/$v-e2e.log"
done
size "$E/build/original-spektra.o" "$E/build/xxh128-spektra.o" | tee "$E/proof/size.txt"
for round in 0 1 2;do
    if ((round%2==0));then order=(original xxh128);else order=(xxh128 original);fi
    for v in "${order[@]}";do
        prefix="-";if ((round==0));then prefix="$E/outputs/$v";fi
        SPK_NUM_THREADS=4 "$E/$v-optical" "$ASSETS" "$E/input.f32" "$prefix" 5 | tee "$E/proof/$v-optical-$round.log"
    done
done
for p in "$E/outputs"/original-*.f32;do q="${p/original-/xxh128-}";cmp "$p" "$q";done
sha256sum "$E/outputs"/*.f32 | tee "$E/proof/output.sha256"
# A direct, isolated test of extra header code memory/undefined behavior.
g++ -std=c++17 -O1 -g -pthread -fsanitize=address,undefined -fno-omit-frame-pointer -I"$CORE" -I"$E" -DSPK_RESEARCH_MEMO_XXH128 "$P/hash_bench.cpp" -o "$E/sanitized-hash"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$E/sanitized-hash" "$E/input.f32" 2>&1 | tee "$E/proof/sanitizer.log"
