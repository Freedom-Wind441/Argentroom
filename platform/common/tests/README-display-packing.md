# Portable display packing: exact owned allocation transfer

This changes only the final `ARBridge` output allocation. The core returns
an independently owned `malloc`/`free` FP32 RGB allocation (`FrameOutput`
or the already-owned band frame). The new code reads all three channels
of each pixel before placing the same rounded RGBA bytes into its consumed
prefix via `unsigned char`. It never mutates the RAW/JPEG input, density
cache, preview reference or optical processing plan. After compaction the
allocation is shrunk with `realloc`; a failed shrink keeps the original
owner and the valid smaller RGBA prefix. Cancellation discards partial
output. The public `ARImage` and platform ownership contracts are unchanged.

A host unit and Linux allocator-failure injection are part of
`AR_BUILD_TESTS=ON` (`ctest -R portable_display_packing`). `display_packing_test.cpp`
also accepts `old|inplace` and a pixel count, and records actual peak RSS,
logical output/allocator capacity and identical output digest. This covers
the isolated output conversion stage, not overall device memory.

A Linux x86_64 GCC 14.2, strict FP, four-thread baseline/candidate proof uses
**fe632c0b6f39c153292db840fb9c76b2bfc7a1ac** and the same pinned official
LibRaw archive/27-patch tree, same core objects and inputs. For reproduction,
compile the baseline `platform/common/ARBridge.cpp` against the candidate's
identical core headers/objects with its `AR_ENABLE_RAW` CMake flags, link
that object before the portable static library, and link a second harness
without it. See `display_packing_render_parity.cpp`. Run both with `geometry`
and the `raw` mode, then `cmp` the entire saved output bytes (not a visual
comparison). `raw` arguments are `<input> <pixelCeiling> <fast 0|1>`.

Actual results:

- Seven direct exact-byte cases include NaN, +/-infinity, negative values,
  threshold rounding and overlapping memory; four cancellation boundaries,
  ASan/UBSan, and injected `realloc` failure pass.
- 32 real shared-engine render cases (12 JPEG/sRGB/P3/Adobe RGB, Fast/Exact,
  positive/negative, grain and crop, plus all 10 physical film edges in both
  orientations) are byte-identical across the two outputs. Combined SHA-256
  `dca799068a1eda8c0b36d08f1269086d6cede0e4d6802c77b3ed3d76fd556f56`.
- CC0 iPhone XS DNG full decode 12-bit input to 16-bit processing, Exact,
  4000x3000 output 48,000,000 RGBA bytes identical. Combined SHA-256
  `900903a3709c260e98dec2d5f64857e6e428adcb60d14f17db8e00397269d5cf`.
- CC0 Sony A7III ARW full decode 14-bit input to 16-bit processing, Fast,
  6000x4000 output 96,000,000 RGBA bytes identical. Combined SHA-256
  `1ec87741bedefd3b863f7e05b5eecdfc19e4dedb48c395faa31887880ec3b92e`.
- Actual bridge/packing ASan+UBSan on the geometry suite and genuine full
  RAW decode to 1MP shows no diagnostics; the separate preexisting core
  static library was not rebuilt with sanitizer for that bridge check.
  Leak detection is unavailable in the traced host environment.
- Isolated 24MP packing process old peak 376320–376448 KiB; in-place
  282624 KiB. Output allocation after shrinking is still 96,002,032 B
  usable capacity in both. 330000 KiB address-space limit causes the old
  RGBA allocation to fail; in-place succeeds with the same digest. 12MP
  isolated peak 188928→142080 KiB. These are not mobile measurements.
- Whole real rendering peaks did **not** materially improve in the two
  tested cases: iPhone XS 1196484→1196428 KiB; Sony 1425616→1425708 KiB.
  The earlier optical/RAW working set dominated the high-water mark. One
  elapsed run per mode varied; no broad speed or energy claim is made.

Keep the 24MP limit, existing alpha/colour encoding, crop/film edge and
stochastic seed behavior. The benefit is removal of an additional whole
RGBA plane during this specific phase; it is not a proof of 48/50MP mobile
support and must not be added to the earlier RGB-output/banded JPEG
research's overlapping memory savings.
