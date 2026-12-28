#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
: "${1:?old native C++ directory}"; : "${2:?decoded RAW FP32}"; : "${3:?work dir}"
BASE="$(realpath "$1")"; INPUT="$(realpath "$2")"; WORK="$(realpath "$3")"
ROOT="$(git rev-parse --show-toplevel)"
D="$ROOT/tools/research/crop_first"
CORE="$ROOT/engine/spektra-core/src/main/cpp"
ASSETS="$ROOT/engine/spektra-core/src/main/assets/spektra"
mkdir -p "$WORK/results" "$WORK/shipping"
export SPK_NUM_THREADS=4
# Decode shape is checked by the CI caller. Per-architecture bitwise A/B, no
# assertion that different compilers' RAW values are identical.
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -pthread -I"$CORE" \
 "$D/preprocess.cpp" "$CORE/runtime/stages/crop_resize.cpp" \
 "$CORE/runtime/stages/autoexposure.cpp" "$CORE/kernels/parallel.cpp" -o "$WORK/preprocess"
"$WORK/preprocess" "$INPUT" | tee "$WORK/results/preprocess.log"
# No sanitizer recovery; all original 596 assertions remain.
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
 -fno-omit-frame-pointer -pthread -I"$CORE" "$D/preprocess.cpp" \
 "$CORE/runtime/stages/crop_resize.cpp" "$CORE/runtime/stages/autoexposure.cpp" \
 "$CORE/kernels/parallel.cpp" -o "$WORK/preprocess-sanitize"
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 \
 "$WORK/preprocess-sanitize" "$INPUT" 2>&1 | tee "$WORK/results/preprocess-sanitize.log"
python3 "$D/build_shipping.py" "$CORE" "$BASE" "$WORK/shipping" | tee "$WORK/results/build.log"
for v in old new; do
 "$WORK/shipping/$v-full" "$ASSETS" "$INPUT" all "$WORK/$v-all" | tee "$WORK/results/$v-all.log"
done
n=0
for f in "$WORK"/old-all-*.f32; do
 cmp "$f" "$WORK/new-all-${f##*/old-all-}"
 ((n+=1))
done
test "$n" = 17
sha256sum "$WORK"/old-all-*.f32 > "$WORK/results/full-output-sha256.txt"
echo "17 full-frame outputs and original input byte-identical" | tee "$WORK/results/complete-parity.txt"
for mode in real tiled; do
 for round in 1 2 3; do
  order="old new"; if [[ "$round" = 2 ]];then order="new old";fi
  for v in $order; do
   prefix="-"; if [[ "$round" = 1 ]];then prefix="$WORK/$v-bench-$mode";fi
   t="$WORK/results/$mode-$round-$v"
   python3 "$D/timed.py" "$t.time" "$WORK/shipping/$v-full" "$ASSETS" "$INPUT" "$mode" "$prefix" | tee "$t.log"
  done
 done
 cmp "$WORK/old-bench-$mode-print-ceiling.f32" "$WORK/new-bench-$mode-print-ceiling.f32"
 sha256sum "$WORK/old-bench-$mode-print-ceiling.f32" >> "$WORK/results/full-output-sha256.txt"
done
for round in 1 2 3; do
 order="old new"; if [[ "$round" = 2 ]];then order="new old";fi
 for v in $order;do
  t="$WORK/results/stage-$round-$v"
  python3 "$D/timed.py" "$t.time" "$WORK/preprocess" "$INPUT" "$v" | tee "$t.log"
 done
done
cat "$WORK/results/"*.time
