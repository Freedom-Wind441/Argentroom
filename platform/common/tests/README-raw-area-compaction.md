# Exact portable RAW area compaction (independent candidate)

Only the transient, move-only `DecodeResult::rgb` allocation is eligible.
No source file, shared RAW proxy, engine cache or input memory mapping is
modified. For target pixel index `j=y*nw+x`, the smallest required source
index is `floor(y*h/nh)*w+floor(x*w/nw) >= y*w+x >= j` for `nw<=w,nh<=h`.
Every earlier completed write index `<j` therefore precedes every source
pixel of the current footprint, including partial overlap between adjacent
areas or equal axes. The bounded coordinates and products are exactly
representable; equal-axis quotients are exact, and a non-unity quotient
is at least 1/32768 above the corresponding integer when nonzero. The
implementation keeps the exact original FP64 summation order, weights and
FP32 output boundary. Each footprint is fully read before writing.

A cancelled/error path releases the exclusive temporary allocation without
publishing it. A successful `realloc` shrink avoids a second destination
allocation. If `realloc` fails, it must leave the original allocation
and count owned and valid. The fallback allocates exactly the target size
and copies the completed output prefix only, never resamples overwritten
source. The original OOM behavior is retained if that allocation also fails.
No new maximum pixels, no approximation/half conversion, no effect on
Android's JNI path; portable ARBridge's existing pre-decode and render
admission limits remain in effect.

## Actual Linux host evidence

- GCC C++17 O3 strict FP: 14,606 complete bit-exact geometric cases;
  exhaustive small dimensions, nearly-unity odd scales, equal axes, steep
  downsizing, subnormal/negative/extreme values; 4 cancellation points and
  invalid geometry with no writes. ASan/UBSan same; Linux wrapped `realloc`
  actually failed and preserved the complete target prefix and sole owner.
  CTest `portable_raw_area_compaction*`: 2/2 pass.
- Actual separately executed baseline (unchanged bridge) and candidate
  bridge linked to the same pinned verified LibRaw/engine archives:
  iPhone XS DNG 12→16bit, Sony A7III ARW 14→16bit, Apple iPhone12Pro
  ProRAW 11→16bit, OM‑1 II ORF 12→16bit; Sony also tested a real full-decode
  3.4×-class crop-aware preview. Both linear display-reference RGBA and
  actual film-developed RGBA plus geometry were compared as binary files
  (not hash-only). All five match exactly. Every actual source SHA stayed
  unchanged. A real ProRAW test against a separately instrumented ASan/
  UBSan candidate bridge also matched; static core and decoder archives
  were unchanged/uninstrumented in that bridge test; leak detection not run.

| Actual source/route | Output | Baseline/candidate binary SHA256 |
|---|---|---|
| iPhone XS, exact | 2000×1500 | 89d52eee2f922276313508c66555717cea6f449fe818b09c22077ac94c0c8bcd |
| Sony ARW, fast | 3000×2000 | d020b6a12d2726565acf0455abb98595d0b80c96fe89649f72d7b78b86e34738 |
| Sony ARW, crop-aware custom WB preview | 817×611 | f1aeec2908f37b8fd08aeabe180e3d9526f631bcd9bd153f3091ef75a0f7f880 |
| iPhone12Pro, exact | 866×1154 | 70a8da9fdde6bbdbaff457526c558d7af2f5fd10158ca4df50285b52fcb99d1b |
| OM‑1 II, fast | 2000×1500 | f059792e9d0a653915e0a6f3a21f964b04d159d4e666495228c780eb973541f2 |

Source identities and license references: `raw-specimens-cc0.json`.
`raw_area_render_parity.cpp` emits actual separately computed reference and
render files; compile against the old/new bridge, use `cmp` and verify
source SHA before/after. Scenario 0 is full-size decode then fast render;
1 is deep crop custom-WB preview; 2 is full-size decode then exact render.

| Isolated synthetic downsample | Baseline peak RSS KiB | Candidate peak RSS KiB | Baseline/candidate target digest |
|---|---:|---:|---|
| 4000×3000→2000×1500 | 177152 | 142080 | d5e10bfcb8be10b2 |
| 6000×4000→4242×2828 | 423168–423296 | 282624 | 92b5478d94df19a8 |
| 8000×6000→6000×4000 | 845056 | 563968 | 55443b0d4ac1dae3 |

The isolated 48→24 MP operation also succeeded under Linux 720000 KiB
RLIMIT_AS where the old target allocation failed; exact same digest.
This is synthetic operation high water, not a 48 MP RAW capture or phone
memory claim. Actual real RAW high waters were almost unchanged because
earlier LibRaw processed bitmap + full linear conversion already dominates:
Sony 451968→451752 KiB, OM‑1 II 380828→380708 KiB, iPhone XS decode
228748→228544 KiB. Do not add isolated allocation savings to earlier peak
RSS results or infer whole-app speed/energy. Retain 24 MP guard and test
on physical hardware before increasing limits.
