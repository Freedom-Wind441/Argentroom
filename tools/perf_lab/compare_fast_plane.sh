#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run from the repository root with the base commit available.
set -euo pipefail
base=${1:-b7be4cfe80a094bae3b2d9e9f9dfeba8e790c3b6}
cpp=engine/spektra-core/src/main/cpp
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
git show "$base:$cpp/kernels/fast_blur.cpp" > "$temp/base.cpp"
flags=(-O2 -std=c++17 -pthread -I"$cpp" -I"$cpp/kernels")
rename=()
for name in fast_multi_gauss_plane fast_multi_gauss_rows fast_dir_gauss_plane fast_dir_gauss_rows fast_gauss_plane fast_gauss_interleaved; do
    rename+=("-D$name=original_$name")
done
"${CXX:-c++}" "${flags[@]}" "${rename[@]}" -c "$temp/base.cpp" -o "$temp/base.o"
"${CXX:-c++}" "${flags[@]}" "$temp/base.o" "$cpp"/kernels/{fast_blur,parallel}.cpp \
    tools/perf_lab/compare_fast_plane.cpp -o "$temp/compare"
SPK_NUM_THREADS=${SPK_NUM_THREADS:-4} "$temp/compare"
