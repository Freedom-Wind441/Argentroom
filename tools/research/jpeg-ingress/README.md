# Independent RGB8 ingress SIMD experiment
This is an isolated **non-product** experiment; do not add the candidate to the
Android CMake target without actual target evidence and separate review.
Baseline is the live opaque RGB8 signed matrix ingress at 3f07c7ca.
Candidate packs the same already-rounded contribution table into four FP32
lanes. The fourth lane is zero and never stored. Addition order stays
(r + g) + b, no FMA/reassociation. Nonopaque, invalid bands and stride checks
are unchanged. Tests compare the real old and candidate operators for every
word of two full 12.29MP RGB8 inputs, signed-profile terms and all eight
dihedral orientations. Also rerun existing native geometry/bounds tests.
Public research-source images are fetched separately and never committed:
Google HDR+ Burst Photography Dataset, https://hdrplusdata.org/dataset.html,
20171106_subset, actual final.jpg from results_20171023 for
0006_20160727_200154_366 and 0043_20160825_193900_964. The workflow checks exact
source SHA-256 before decoding; Python Pillow produces the same RGBA bytes
for both operators. The signed wide test coefficients are a mathematical
fixture, not a claim either original JPEG has P3 primaries.
Host kernel timings are not end-to-end export or phone timings. The 270-degree
prototype showed variable and sometimes worse x86_64 speed; leave that product
path untouched absent independent evidence. An ARM64 VM also does not measure
Snapdragon/Dimensity battery or phone memory bandwidth.

## Integrated follow-up
The integrated kernel is now copied verbatim from the independent Android
camera branch (tree 078535407ad26acbf82bd556c86905f47d881f40). It activates
only on Clang aarch64 and retains the old path otherwise. `scalar_reference.cpp`
is the exact old product file from 3f07c7ca, compiled into a separate namespace
for A/B. The follow-up uses the actual CMake per-source strict float options and
separately compiles the genuine Android JNI and kernel translation units with
NDK 28.2.13676358. This tests integration and ABI, not Android device execution.
