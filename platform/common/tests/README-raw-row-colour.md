# Opt-in exact row-colour RAW ingress research

This research is **off by default**. Only a portable build explicitly using
`-DAR_EXPERIMENT_RAW_ROW_COLOUR=ON` defines both the bridge switch and
`SFRAW_ENABLE_EXACT_ROW_COLOUR` in the decoder. Default Android/JNI builds
have no row implementation compiled, no callback, and keep the existing
path. The callback is synchronous and program-owned, not user input. The
24,000,000 pixel render cap and all pre-decode admission, full demosaic,
precision/metadata, source-sensor and input-file limits are unchanged.

## Actual operation

The former route held the processed LibRaw 16-bit bitmap plus a complete
RGB32F result, then converted the result to ProPhoto and downsampled to
the requested output. An already qualified substantial (at least 25%)
reduction can choose the **same** actual crop-aware integer geometry before
allocating that complete RGB32F image. LibRaw has already performed the
same actual sensor decoding, usable/inset crop, demosaic, metadata and
camera WB; the original nearest-step preview operation, when requested,
is preserved. The callback never admits a larger source or output.

For every source row, retain the old `uint16 × float32 scale` conversion,
then original `applyAcesWhiteBalance`, CAT→float32, tint→float32 and the
unchanged ACES→ProPhoto double-precision matrix→float32. Only after those
boundaries does `raw_exact_area_rows.h` integrate the **same** fractional
area weights in FP64, with each output's summands in the exact same
source-y then source-x order and final float32 rounding. Original row
coordinates, crop and source-grid identities are not changed. Consecutive
fractional footprints may share one final row; the one-row cache keeps
that exact converted row and never applies the per-pixel calibration twice.
The full decoded coordinate system is kept in separate metadata. The
bridge rechecks its original area plan against the streamed result; it
must not shrink/crop that result twice. The spectral engine sees the same
linear input, AE meter, crop, dimensions, film seed and data.

The row workspace contains one RGB32F source row, 4 FP64 accumulators per
target pixel across a single row, and the horizontal footprints. A full
output is still allocated, but the previous full-source float array is
never allocated on the selected route. Any spatial chroma clean-up, no
reduction, invalid or near-identity portable geometry keeps the original
path. Cancellation before admission, during source transfer, WB/matrix,
row integration, or before completion discards all partial output. No
source file or original memory mapping is mutated. This is not the separate
spectral-output streaming experiment, and the results are not additive.

## Actual numerical and lifecycle evidence (Linux x86_64)

- Strict-FP C++17 O3: 14,181 independent complete geometry comparisons
  against the already bit-exact late area route, exhaustive small sizes,
  fractional overlaps, odd sizes, near identity, one-pixel axis, negative
  and subnormal values. Every source row was loaded exactly once and in
  order. 10 controlled cancellation points, loader failure, invalid target.
  CTest 1/1; independent ASan/UBSan pass.
- Actual CC0 RAW decode via pinned LibRaw 0.22.2: iPhone XS DNG, Sony A7 III
  ARW, iPhone12Pro companded DNG/ProRAW, OM-1 II ORF. Six real configurations
  covering as-shot, custom, tungsten, daylight, calibrated as-shot, full
  and half/nearest-step preview, and explicit chroma clean-up fallback.
  All emitted **entire FP32 buffers** and actual decoded geometry/precision
  match byte-for-byte with separate full-decode-then-area baselines. The
  no-op/invalid target paths agree, actual cancellation after the geometry
  callback publishes no data, and all four original SHA-256s are unchanged.
- Actual portable bridge reference and film-developed RGBA files: five
  scenes (including real Sony deep crop with custom WB, neither inflated nor
  reduced export) equal the independent old `raw_area_render_parity` files
  documented in `README-raw-area-compaction.md`, by direct `cmp`, not just
  hashes. The final extracted helper was separately rebuilt and repeated all
  six float and all five end-to-end comparisons. Actual modified decoder
  and ARBridge ASan/UBSan passed a real ProRAW float, Sony preview float,
  iPhone full-source-decode Exact developed image and source cancellation;
  core/LibRaw static archives unchanged and uninstrumented during these
  bridge tests; leak checking not run. The final compile gate was separately
  verified with a default-off iPhone and enabled Sony exact float proof.

| Actual source, configuration | Output | FP32 file hash (old = new) |
|---|---|---|
| iPhone XS as-shot | 2000×1500 | 1ccc95eb43b4c39afbdf7d4b036db38418890463f1f3e6ddade9e22a941750da |
| Sony full custom | 3001×1999 | 986b5d2be8d2e22b6622150afea34638bc33b0ff019bc94313eb4cad3227ed26 |
| ProRAW tungsten | 866×1154 | 66595ef6c0e7f0295731c69591a2e0210b54561443ea12c4c3281aed30d1a6b6 |
| OM-1 II calibrated-as-shot | 2501×1875 | 269ab5f12e11bfce3d8e3fd5fd6b5217e0ab8fa304663ae184eab7e791b2584b |
| Sony half/step3 daylight | 503×337 | a8699b7fc6b4a53886df0574877aa2bbfda52951a8e57a57dc5671729394ad80 |
| iPhone XS chroma=5, fallback | 503×337 | 7eb5577409c7eda29635b7ca463568edefa0f339898690aea2666a47e156c1df |

The hashes include actual original/target geometry, effective/processed
precision and existing preview descriptor before the full FP32 payload.
Source identity references: `raw-specimens-cc0.json`.

## Measured memory and performance, never a phone benchmark

Full real source decoding to reduced exact linear pixels in separate host
processes, same actual source and WB; peak RSS measured for complete decode
and output creation (not just an isolated allocation):

| Source → target, actual | Late area peak KiB | Row area peak KiB | Reduction |
|---|---:|---:|---:|
| XS 4032×3024 → 2000×1500 | 228188 | 180304 | 46.8 MiB |
| Sony 6000×4000 → 3001×1999 | 451148 | 359112 | 89.9 MiB |
| ProRAW 3024×4032 → 866×1154 | 240832 | 217132 | 23.1 MiB |
| OM-1 II 5184×3888 → 2501×1875 | 380072 | 303328 | 74.9 MiB |
| Sony 1000×667 half/step3 → 503×337 | 122468 | 122332 | 0.13 MiB |

Measured full native bridge render high waters (includes actual reference +
film render, not phone app/codec/compositor): Sony 24 MP→6 MP Fast
451740→411176 KiB; Sony deep crop custom WB 451452→359784 KiB;
OM-1 II 380524→303924 KiB; ProRAW 241704→217752 KiB; XS Exact
318092→317164 KiB (render stage dominates this source). Three additional
alternating Sony 24MP→6MP runs, all bytes equal: decode p50 2690.20→2396.99 ms
(~10.9% faster on this host), full native peak RSS p50 451720→411284 KiB.
These measurements exclude phone-side memory and aren't a promised device
speed or render-size increase. Final recheck showed comparable memory but
wall-clock variation; the memory benefit is the more robust evidence.

## Reproduce

Build two separate portable CMake trees with `AR_BUILD_TESTS=ON`, full
pinned RAW, strict existing FP options, and the experiment OFF / ON.
`ar_raw_exact_area_rows_test` runs independently of RAW support. A RAW
build also includes `ar_raw_row_colour_float_parity` and
`ar_raw_area_render_parity` executables. Run the float test with `old` and
`new` on the enabled binary (or `old` on the off binary). Arguments:
`<route> <source> <output> <width> <height> <WB 0..4> <half 0|1> <maxLongEdge> <chroma>`.
Useful special routes: `identity`, `invalid`, and `cancel`. Bridge harness:
`<assets> <source> <output> <scenario 0|1|2> <pixel cap>`. Compare emitted
files with `cmp` and source SHA before/after. The current admission remains
unchanged until actual mobile memory footprint and renderer parity are proved.
