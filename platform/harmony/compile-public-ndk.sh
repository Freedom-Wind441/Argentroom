#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# This compiles the genuine ARM64 native part against PUBLIC OpenHarmony
# API 20, NOT a proprietary HarmonyOS NEXT package. No signing/upload.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
: "${OHOS_PUBLIC_NATIVE:?Path to the verified OpenHarmony 6.0 Linux native SDK}"
: "${OHOS_NDK_OUT:?Fresh output directory for native verification}"
NATIVE="$(realpath "$OHOS_PUBLIC_NATIVE")"
OUT="$(realpath -m "$OHOS_NDK_OUT")"
test -f "$NATIVE/build/cmake/ohos.toolchain.cmake"
test -f "$NATIVE/oh-uni-package.json"
test ! -e "$OUT" || { echo 'Choose a fresh output directory' >&2; exit 2; }
mkdir -p "$OUT"
python3 - "$NATIVE/oh-uni-package.json" <<'PY'
import json,sys
p=json.load(open(sys.argv[1]))
assert str(p.get('apiVersion'))=='20',p
assert p.get('version')=='6.0.0.47',p
print('Official public SDK component:',p)
PY
cp "$NATIVE/oh-uni-package.json" "$OUT/sdk-identity.json"
if test -f "$NATIVE/NOTICE.txt"; then sha256sum "$NATIVE/NOTICE.txt" > "$OUT/sdk-notice.sha256"; fi
"$NATIVE/llvm/bin/clang" --version | tee "$OUT/clang.txt"
cmake -G Ninja -S "$ROOT/entry/src/main/cpp" -B "$OUT/build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$NATIVE/build/cmake/ohos.toolchain.cmake" \
  -DOHOS_ARCH=arm64-v8a -DOHOS_PLATFORM=OHOS -DOHOS_STL=c++_shared \
  -DAR_ENABLE_RAW=ON -DAR_BUILD_TESTS=OFF | tee "$OUT/configure.log"
cmake --build "$OUT/build" --target entry --parallel "${OHOS_BUILD_JOBS:-2}" | tee "$OUT/build.log"
SO="$(find "$OUT/build" -type f -name libentry.so | head -1)"
test -f "$SO"; cp "$SO" "$OUT/libentry.so"
file "$OUT/libentry.so" | tee "$OUT/elf.txt"
"$NATIVE/llvm/bin/llvm-readelf" -h -d "$OUT/libentry.so" | tee -a "$OUT/elf.txt"
python3 - "$OUT/libentry.so" <<'PY'
import struct,sys
with open(sys.argv[1],'rb') as f:p=f.read(64)
assert p[:6]==b'\x7fELF\x02\x01',p[:8]
assert struct.unpack_from('<H',p,18)[0]==183,'not AArch64'
assert struct.unpack_from('<H',p,16)[0]==3,'not ET_DYN'
print('Confirmed little-endian ARM64 shared ELF')
PY
grep -q 'libace_napi.z.so' "$OUT/elf.txt"
sha256sum "$OUT/libentry.so" | tee "$OUT/libentry.sha256"
printf '%s\n' 'OpenHarmony API20 native compatibility only. Not an ArkTS compile, HAP, installation or proprietary HarmonyOS NEXT SDK.' > "$OUT/scope.txt"
