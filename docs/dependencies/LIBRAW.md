# LibRaw dependency and qualification record

Status: implemented for ticket [Patch LibRaw to 0.22.2 and add hostile-RAW regression coverage](https://github.com/thetechgeekko/Spektrafilm-android/issues/165). This record describes the candidate dependency; the separate legal-distribution gate remains open.

## Pinned upstream

| Field | Value |
|---|---|
| Version | `0.22.2` |
| Official archive | `https://www.libraw.org/data/LibRaw-0.22.2.tar.gz` |
| Archive size | `1,682,962` bytes |
| Archive SHA-256 | `de86b035655accff8d4010f1a221fdf50d353cb7b1422ba26f14a0db92612cfa` |
| Audited patched-tree SHA-256 | `465af22ee1057f858298a927840fc4cba1a6ea27a6ebed41613cd0003c3136dd` over the sorted 100-file source/header manifest |
| Annotated Git tag object | `24fa7e5463cbf8b8615dbd2b16c933a294d52400` |
| Peeled release commit | `b93f6e45c194f5df9b02a43b1af9a54b4f41f33f` |
| Signature | The annotated tag is not signed; the official URL plus archive SHA-256 is the shipping trust anchor. |

The official archive's critical decoder, postprocessing, version, and copyright
files were byte-compared with tag `0.22.2`. The build uses a version-stamped
FetchContent name, so an existing `0.21.x` `_deps` tree cannot satisfy the pin.
The three old independently editable cache variables were removed from the
build contract. Release and RelWithDebInfo configurations reject
`SFRAW_LIBRAW_SOURCE_DIR`; that override is only for verified debug/offline work.

`lib/libraw/cmake/LibRawVendor.cmake` verifies the archive, every local patch
hash, exact version macros, security contracts, the 100-file patched-tree
aggregate, and the hostile-column guard. Missing, stale, or locally mutated
source is fatal: a runtime decoder stub is no longer a release-capable result.

## Ordered patch series

The complete manifest and patch hashes are in
[`lib/libraw/patches/README.md`](../../lib/libraw/patches/README.md).

| Patch | Reason and upstream disposition |
|---|---|
| `0001-openmp-wavelet-initialize-size.patch` | Restores the initializer missing from the OpenMP branch in LibRaw issue #842. The defect is present in 0.22.2 and current upstream had no merged fix at qualification time. |
| `0002-newsubfiletype-unsigned.patch` | Source portion of upstream PR #853 / commit `d9437df…`; removes issue #844's file-controlled float-to-signed-int UBSan overflow and retains the full TIFF `LONG`. |
| `0003-ljpeg-zero-category.patch` | JPEG lossless Huffman category zero means a zero difference. Handles it before the otherwise undefined `1 << (len - 1)` and rejects categories outside `0..16`; issues #367/#473 were closed upstream as damaged-input/GIGO without a fix. |
| `0004-bound-tiff-metadata-allocations.patch` | Adds a cumulative identify-time member-allocation ceiling, exact payload reads, and duplicate rejection for allocation-bearing strip/XMP/opcode tags. Android and the host gate set the ceiling to 16 MiB. |
| `0005-bound-lossless-jpeg-work.patch` | Bounds embedded SOF3 decoded samples to a conservative raw-geometry allowance and the configured raw-memory budget, preventing small category-zero entropy from becoming an availability/CPU bomb. |
| `0006-bound-dng-tile-streams.patch` | Bounds DNG tile streams and cumulative internal-LJPEG sample work. |
| `0007-bound-sony-ljpeg-work.patch` | Validates Sony tiled-LJPEG geometry and bounds tile/setup work. |
| `0008-bound-ljpeg-segments.patch` | Makes marker parsing exact, allocation-checked, and work-bounded. |
| `0009-bound-ljpeg-setup-work.patch` | Accounts Huffman/quantization setup work for each LJPEG stream. |
| `0010-harden-hasselblad-ljpeg.patch` | Rejects invalid Hasselblad geometry, categories, and stores. |
| `0011-harden-ljpeg-idct.patch` | Checks predictor/IDCT arithmetic before narrowing. |
| `0012-harden-cr2-slice-arithmetic.patch` | Validates CR2 slice geometry and widens index arithmetic. |
| `0013-harden-canon-sraw.patch` | Validates Canon sRAW rows, slices, components, and signed arithmetic. |
| `0014-bound-identify-ljpeg-work.patch` | Applies a cumulative LJPEG setup budget during identify/probe paths. |
| `0015-bound-fp-dng-compressed-work.patch` | Validates compressed float-DNG offsets, sizes, and cumulative work. |
| `0016-bound-canon-sraw-white-balance.patch` | Rejects non-finite/out-of-range Canon sRAW white-balance scaling. |
| `0017-make-ljpeg-idct-init-thread-safe.patch` | Replaces racy first-use IDCT writes with immutable initialization. |
| `0018-bound-identify-maximum-shift.patch` | Defines maximum/black shifts for float and high-bit TIFF metadata. |
| `0019-bound-hasselblad-predictor-arithmetic.patch` | Widens and range-checks Hasselblad predictor accumulation. |
| `0020-bound-olympus-metadata-and-arithmetic.patch` | Validates Olympus 14-bit metadata, exact refills, unary work, shifts, predictors, and pixel narrowing. |
| `0021-harden-panasonic-c8-decoder.patch` | Preserves raw C8 metadata counts, validates tables, destination geometry and each in-file source range, enforces bit budgets, and defines predictor arithmetic plus OpenMP error reduction. |
| `0022-bound-fixed-header-string-reads.patch` | Bounds identify and MakerNote fixed-header comparisons and the dormant X3F model probe. The host gate enables X3FTOOLS to qualify this seam; it does not qualify the full optional parser for Android. |
| `0023-record-local-modification-notices.patch` | Adds a dated Spektrafilm Android modification notice to every upstream file changed by patches 0001–0022. This is a notice-only patch; aggregate `2fb59481…` is retained only as the exact migration input to the 23-patch notice tree. |
| `0024-define-xtrans-negative-index-arithmetic.patch` | Rewrites X-Trans neighbor offsets from undefined `-i << c` to the intended `-(i << c)`. A valid 520 x 520 public-seam X-Trans DNG keeps the exact pre-fix float digest while ASan/UBSan stays clean; the digest is build-configuration-sensitive, so the host contract test pins one value per leg: `5238915555911424415` serial (matching the pre-fix capture), `2892219489530756344` OpenMP. |
| `0025-define-icc-s15fixed16-conversion.patch` | Rounds generated ICC XYZ coefficients in the signed domain before defined s15Fixed16 word encoding, preserving negative ACES matrix entries without floating-to-unsigned undefined behavior. |
| `0026-harden-lossy-dng-jpeg-loader.patch` | Hardens the lossy-JPEG DNG loader reached once libjpeg-turbo is linked: the tile-stream bound of 0006, 8-bit single-scan Huffman JPEG tiles only, no decompressor leak on a libjpeg error, `MapPolynomial` clamped before the `ushort` conversion, a defined default curve for every plane, and the legacy Kodak JPEG loader kept unreachable (`LIBRAW_NO_KODAK_JPEG`). |
| `0027-preserve-olympus-terminal-lookahead.patch` | Preserves all earlier bounds while separating deterministic machine-word lookahead from actual consumed source bits. Real OM-1/OM-1 II decompression and the preceding E-M1 II reference are byte-identical to the official ordinary decoder. |
| `0028-define-crx-next-symbol-arithmetic.patch` | Defines the existing CRX next-symbol estimate in uint32 arithmetic, avoiding a negative signed shift on a genuine EOS R8 CR3 without changing ordinary image bytes. |

Panasonic C8 codebooks are intentionally decoded in metadata order. Requiring a
prefix-free table would reject a real S5M2 table whose 8-bit entry shadows two
12-bit entries. The patch instead validates every entry and rejects an unmatched
`huff_index == 17` fail-closed; this is a deliberate divergence from upstream's
implicit zero fallback. Captured GH6, GH7, G9M2, and S5M2 codebooks cover all
input prefixes and therefore do not use that fallback.

LibRaw 0.22.2 already contains the CR2Slice column bound for
CVE-2026-21413 / TALOS-2026-2331 and the truncated Sony YCC fix. The resolver
checks the hostile-column bound rather than applying a duplicate patch.

## Android build contract

- NDK `28.2.13676358`, CMake `3.22.1`, C++17, `c++_shared`.
- ABIs: `arm64-v8a`, `armeabi-v7a`, and `x86_64`.
- Gradle passes `SFRAW_ENABLE_OPENMP=OFF` explicitly, so a stale external-native
  cache cannot retain an earlier experimental opt-in.
- Official release archive is compiled statically into `libsfraw.so`.
- Definitions: `LIBRAW_NODLL`, `LIBRAW_CALLOC_RAWSTORE`,
  `LIBRAW_MAX_PROFILE_SIZE_MB=16`, `LIBRAW_MAX_METADATA_ALLOC_SIZE_MB=16`,
  `NO_JASPER`, `USE_JPEG`, `LIBRAW_NO_KODAK_JPEG`, and `USE_ZLIB`; LCMS stays
  disabled by omitting every `USE_LCMS*` define.
- `USE_JPEG` links libjpeg-turbo 3.1.4, built unmodified from its SHA-256-pinned
  release by `lib/libraw/cmake/LibJpegTurboVendor.cmake` (static, libjpeg API only,
  no arithmetic decoder, `-fexceptions -funwind-tables` because LibRaw's libjpeg
  error handler throws through C frames). It enables lossy-JPEG DNG
  (Compression 0x884C), hardened by patch 0026. `LIBRAW_NO_KODAK_JPEG` keeps the
  legacy Kodak JPEG loader unreachable, as it was under the former `NO_JPEG`.
- RawSpeed and Adobe DNG SDK glue are compiled inert because `USE_RAWSPEED` and
  `USE_DNGSDK` are not defined.
- Shipping `RelWithDebInfo` now uses `-O3 -g -DNDEBUG` with NDK hardening flags,
  not the previous accidental `-O2`.
- A sorted `libraw-sources-0.22.2.txt` source manifest is generated in each
  native build directory.
- `raw_decoder.cpp` has a compile-time exact-version assertion, explicitly pins
  LibRaw wavelet `threshold = 0`, caps encoded input at 64 MiB and LibRaw's
  per-unpack raw-store budget at 128 MiB, and rejects declared/adjusted/stretched
  frames above 12 MiPixels on 64-bit or 8 MiPixels on 32-bit. The dimension gate
  runs after identify and again after unpack; the processed image is checked
  before float allocation. It includes ActiveArea margins and DefaultScale.
- `RawInputLimits` applies the same 64 MiB ceiling to byte arrays, byte buffers,
  streams, and the Coil peek path before they can grow the ART heap.

## OpenMP exactness decision

OpenMP is default-off and forbidden in shipping Release/RelWithDebInfo builds.
It may be enabled in Debug solely for sanitizer and qualification work. This is
an exactness gate, not a claim that serial decoding is the final performance
design.

On an arm64 SM-S948W (Android 16), the compressed X100S RAF supplied with
upstream issue #845 was decoded five times using patched LibRaw 0.22.2 with
OpenMP. All five float-output SHA-256 values differed. Comparing two runs found
45,146 changed float values (`0.0925%`), maximum absolute delta `0.0159025`.
Serial 0.22.2 produced one identical digest in three runs:

`c18a1e36f5f1f5cc9b20599e44ef8a10b708d68cea6458915865f3b7c2531d8e`

Serial versus one OpenMP result differed in 193,445 values (`0.3965%`), with a
maximum absolute delta of `0.0321387`. This directly reproduces the upstream
nondeterminism on 0.22.2; enabling OpenMP would violate the requested exact
contract. Ticket [Finish RAW decode optimization on patched LibRaw release builds](https://github.com/thetechgeekko/Spektrafilm-android/issues/158)
must find a qualified deterministic policy rather than toggling the flag back on.

## Supported-corpus comparison

Private user captures are never committed or uploaded. Two user-authorized DNGs
were decoded locally through the same Android arm64 public seam; only aggregate
results and derived output digests are recorded.

| Local sample | Shape | 0.21.4 repeatability | 0.22.2 serial repeatability | Reviewed old/new change |
|---|---:|---|---|---|
| MotionCam DNG | `2736x3648x3` float32 | 2/2 `4f363d4a…` | 3/3 `1f83e610…` | Same shape; 144,869 values changed (`0.4838%`), mean absolute delta among changes `1.106e-5`, maximum `0.048809`, no non-finite values. |
| Second DNG sample | `3060x4080x3` float32 | 2/2 `0991b189…` | 3/3 `f1c23a56…` | Same shape; 687 values changed (`0.001834%`), mean absolute delta among changes `1.079e-5`, maximum `0.0020843`, no non-finite values. |

The changed buffers are not silently labelled “bit-identical.” Current stable
rawpy `0.27.0` uses LibRaw `0.22.1`; direct uint16 postprocess comparisons also
produce different digests for both DNGs and the Fuji sample under 0.22.1 versus
0.22.2 (desktop half: `tools/parity/rawpy_decode_digest.py`, which needs a real rawpy 0.27
environment rather than `tools/parity/setup_env.sh`; Android half:
`lib/libraw/src/test/cpp/libraw_processed_probe.cpp`). The security-upgraded 0.22.2 serial output is the Android candidate
baseline. [Pin the latest Spektrafilm upstream and generate a parity manifest](https://github.com/thetechgeekko/Spektrafilm-android/issues/189)
must pin the desktop rawpy/LibRaw build to the same reviewed decoder or explicitly
approve and version the deviation before global parity can be claimed.

A current Samsung Expert RAW DNG on the same phone used JPEG-XL compression
(`0xCD42`). The module safely returned the typed JPEG-XL fallback result; it did
not decode sensor-linear pixels. That capability is not counted as supported
corpus and requires its own high-bit exact codec decision.

## Hostile-input and fuzz gates

The standalone host project under `lib/libraw/src/test/host` builds the exact
pinned/patched source and exercises the public sequence
`open_buffer -> unpack -> dcraw_process` with bounded inputs.

- Clang ASan + UBSan regression: issue #844's exact 64-byte TIFF plus
  project-generated truncated/malformed lossless-JPEG DNGs and a complete
  category-zero/hostile-CR2Slice public-seam case for CVE-2026-21413.
- Runtime and compile-time `0.22.2` assertions.
- Production caps: 64 MiB encoded input, 128 MiB LibRaw raw store, 12 MiPixels
  on 64-bit / 8 MiPixels on 32-bit, and 16 MiB each for embedded ICC data and
  cumulative identify-time metadata allocation. The fuzz runner deliberately
  uses a stricter 16 MiB per-input operational cap.
- Official OSS-Fuzz-style libFuzzer entry point, including parameter variation
  and all reachable public processing stages.
- CI independently runs the shipping-serial and OpenMP-required sanitizer
  variants, then a bounded fuzz smoke on every change and before signing.
- The OpenMP wavelet patch is compiled and executed under sanitizer coverage
  even though the shipping decoder is serial.

Local decoder evidence at implementation time used a byte-verified official
archive plus the 22 behavioral hardening patches. Patch 0023 subsequently added
notices only. Patch 0024 then defined X-Trans negative-neighbor index arithmetic
without changing its exact float output: the independently captured pre-fix and
patched digests were identical (`5238915555911424415`, shipping-serial), proving
the rewrite arithmetic-neutral; CI’s serial leg reproduces that exact value.
The digest is build-configuration-sensitive — the OpenMP leg deterministically
produces `2892219489530756344` — so the contract test pins one value per leg. Patch 0025 defines signed ICC
s15Fixed16 conversion while retaining negative ACES profile coefficients. The
25-patch `bc463c30…` aggregate passed all 7/7 shipping-serial host CTests
under Clang 18.1.3 ASan + UBSan + float-cast-overflow on 2026-09-01, including
both-endian hostile next/reduced IFDs and the complete RAW precision contract.
Patch 0026 (2026-11-07) hardens the lossy-JPEG DNG loader that `USE_JPEG` makes
reachable. The preceding 26-patch `29be4007…` aggregate, built with libjpeg-turbo
3.1.4 under GCC ASan + UBSan + float-cast-overflow, passed the host suite
including the new `sfraw.lossy-dng.contract` (baseline decode and descriptor,
progressive and non-JPEG tiles failing closed without leaks, a NaN /
out-of-range `MapPolynomial`, and a lossy BlackLevel failing closed). The
X-Trans digest check in `sfraw.raw-precision.contract` matched the serial pin
(`5238915555911424415`) with `OMP_NUM_THREADS=1`; with OpenMP threads on this
local GCC host it varied between runs (the OpenMP pin and other values), which is
independent of this change because no X-Trans or demosaic code was touched.
Earlier #165 qualification passed 4/4 CTest
targets in both shipping-serial and OpenMP-required builds. The dedicated
first-use concurrency target passed under ThreadSanitizer; WSL required
`setarch x86_64 -R` only to avoid its known shadow-memory/ASLR collision. Clang
18 libFuzzer completed 1,000 public-LibRaw and 1,000 bounded-sniffer iterations
over 82 deterministic seeds without a sanitizer finding. The corpus covers
CVE-2026-21413, issue #844, malformed LJPEG, duplicate/aggregate metadata,
ActiveArea, DefaultScale, profile, input, raw-store, dimension budgets, Sony and
Samsung signed shifts, Hasselblad predictors, Olympus metadata/unary/predictor
paths, Panasonic C8 table/stripe/bit/arithmetic contracts, fixed-size identify
and MakerNote headers, and tail-boundary X3F model probes. Exact Panasonic
controls assert one- and two-stripe planes, S5M2 ordered first-match output, and
stable negative/signed predictor digests. An OpenMP-required Android arm64 build ran
the positive wavelet control and hostile fixtures on an SM-S948W. The final
shipping `RelWithDebInfo` library built for all three ABIs. The local unstripped
ELF SHA-256 values were `754dc24950dde15a1976744c33889c65365e137b096d828c1558a811ac346785`
(arm64-v8a), `c3742e652e26efca6ec2bbefc59fd8de3b8993e58e9299c36de884885c8f9fd8`
(armeabi-v7a), and
`4694f9a54018eea767cd53b1dc6d4b723eedc8ae33822ce2ca61b43e22d80d2a`
(x86_64). The arm64 file retained that exact hash after transfer, then decoded
the generated 256 x 256 positive DNG three times on that device with one
byte-identical output SHA-256:

`afcbd0a0e19bfbec3f47cadd63a74f17174b4b812c1b01ab29f4b0b2b04c0200`

The final arm64 binary also rejected the 64-byte non-terminated identify and
MakerNote controls through the production wrapper (`status=4`, LibRaw `-2`)
without a Java or native crash. A fresh three-ABI Debug rebuild, unit-test run,
APK install, and cold launch completed afterwards; the activity resumed in
402 ms and its process log contained no fatal exception or signal.

Two negative configuration gates also passed: shipping builds reject both a
local source override and `SFRAW_ENABLE_OPENMP=ON`.

Residual compatibility work is explicit rather than silently waived: qualify
real Olympus/OM 14-bit captures against the unary policy, add isolated causal
controls for the Olympus carry-refill and shift-31 branches, and add real RAWs
when Panasonic publishes a codebook not represented by GH6/GH7/G9M2/S5M2.
Android must also keep `USE_X3FTOOLS` disabled until the
[Qualify optional X3F support before Android enablement](https://github.com/thetechgeekko/Spektrafilm-android/issues/191)
closes the property-list minimum/even-length contract (including the current
`data_size / 2 - 2` underflow) and adds MemorySanitizer coverage for initialized
metadata strings. The host-only model-boundary tests are not that enablement
approval.

## Upstream security monitoring

As of 2026-08-30, upstream LibRaw issues
[#840](https://github.com/LibRaw/LibRaw/issues/840) and
[#843](https://github.com/LibRaw/LibRaw/issues/843) are open mirrors of
access-restricted OSS-Fuzz reports. Their public pages expose neither crash type,
reproducer, affected decoder, nor fix, so applicability to this enabled public
seam cannot be proved or dismissed. The local caps, sanitizer regressions, and
bounded fuzz smoke reduce exposure but do not constitute an upstream fix.
Recheck both reports before every release; if details disclose memory corruption
reachable in an enabled codec, hold release until a reviewed patch and regression
land. The dedicated monitoring ticket owns this residual risk.

## Stale-cache recovery and rollback

The patched-tree aggregate intentionally makes an edited or partially patched
`_deps` tree fail closed. Resolve the exact build directory first, then remove
only that generated directory (for Android, the affected ABI subtree under
`lib/libraw/.cxx`; for the standalone gate, the explicitly named
`build/libraw-host-*` directory) and reconfigure. Never point a shipping build at
an old `0.21.x` tree or enable the no-LibRaw stub as a workaround.

A dependency rollback is a reviewed pin change, not a cache edit. Update the
version, official URL/archive hash, ordered patch hashes, patched-tree aggregate,
source assertions, corpus expectations, and this record together; then rerun
all host sanitizers/fuzzers, Kotlin tests, three Android ABIs, and device corpus
qualification. If any of those are unavailable, keep the release gate closed.

## Codec and license boundaries

<!-- libraw-license-route: LGPL-2.1-only -->

LibRaw Android distribution route: LGPL-2.1-only.

Native precision-parity support in this build includes uncompressed RAW/DNG and
internal lossless-JPEG/LJ92. Floating-point DEFLATE
(`Compression=8`, `SampleFormat=3`) is parsed only by the audited dependency
corpus: the wrapper rejects it before LibRaw's quantizing memory-bitmap handoff.
It, integer/linear Compression 8, and Adobe 0x80B2 deflate use the dedicated
`DEFLATE_DNG` fallback classification. Lossy-JPEG DNG (0x884C, 8-bit LinearRaw)
decodes natively through libjpeg-turbo and is labelled `LossyCompressed`: full
resolution, 16-bit linearised levels, but lossy samples. JPEG-XL DNG is not
enabled; every platform fallback is display-referred and is not equivalent to a
high-bit scene-linear RAW decode.

The v1 wrapper binds DNG metadata to the single non-reduced RAW IFD matching
LibRaw geometry before and after unpack; root `DNGVersion` is the only inherited
tag. Any valid or malformed non-root `DNGVersion` is hostile and rejects for a
recognized TIFF even when IFD0 does not establish semantic DNG identity. Its
bounded pre-open walk also rejects malformed/missing eligibility fields
for every non-reduced RAW-looking IFD, plus unsafe BlackLevel conversion data in
every walked IFD, including reduced/non-selected images. Both buffer and fd
entry points therefore stop before `LibRaw::open_buffer`; a test-only observer
asserts zero dependency-open attempts. `BlackLevelDeltaH/V` presence is also
dependency-wide across bounded next/SubIFD paths, reduced images, and malformed
eligibility. The walker tracks ten distinct IFD offsets, matching LibRaw's
`LIBRAW_IFD_MAXCOUNT`, follows forward or backward next links, and rejects cycles,
aliases, malformed/duplicate/over-capacity SubIFD declarations, out-of-bounds
edges, and any depth/capacity exhaustion as incomplete before dependency open.
An `II`/`MM` header with wrong or truncated TIFF magic is likewise rejected before
LibRaw's endian-header dispatch. The review matrix proves 17 hostile classes in
two byte orders through buffer and fd (68 zero-open assertions). Verified Bayer 2×2 and X-Trans 6×6
additionally require the RGB-identity
`CFAPlaneColor` mapping and rectangular `CFALayout` (including their specified
defaults). Duplicate, malformed, remapped, or staggered selected-IFD tags fail
before dependency parsing and preview tags cannot provide RAW provenance.

Three/four-sample LinearRaw is qualified only with uniform BitsPerSample and
SampleFormat arrays, chunky planar configuration, no ExtraSamples, a 1×1 black
repeat, exact per-sample BlackLevel/WhiteLevel counts, and a complete local
two-illuminant ColorMatrix1/2 pair. Matrix type, dimension, payload,
denominators, and every plane row are checked pre-open; promoted matrices and
LibRaw's output coefficients must keep every plane finite and active after
identify. Spatial row×column×sample black matrices, custom CFA tables, and
`BlackLevelDeltaH/V` fail with `PRECISION_METADATA` until a versioned contract
can carry them. Every SHORT/LONG/RATIONAL BlackLevel element is parsed and bounded
against the selected declared-bit maximum before `LibRaw::open_buffer`; fractional,
zero-denominator, and out-of-range rational values cannot enter LibRaw conversion.

LinearRaw level validation and effective-bit derivation use exactly its active
three or four sample planes, and its public black/white lists have that same
length. CFA keeps four LibRaw level slots so the second-green plane is preserved.

LibRaw offers a choice of LGPL-2.1-only or CDDL-1.0. The distribution route for
this static integration is **LGPL-2.1-only**; both upstream license texts remain
included for provenance. The deterministic source/relink bundle, notices, and
SBOM are technical evidence, not legal advice. The election itself lives in
`lib/libraw/compliance/license-decision.json`; see [Resolve LibRaw static-link compliance and publish a complete license/source bundle](https://github.com/thetechgeekko/Spektrafilm-android/issues/166).

`tools/compliance/libraw_bundle.py` authenticates an explicitly supplied official
archive against the resolver's size and SHA-256 pins, applies all ordered patches,
checks the final 100-file aggregate, and writes a deterministic source/relink ZIP.
The ZIP contains canonical SPDX 2.3 JSON at `sbom.spdx.json`; `--sbom-output`
writes a byte-identical release sidecar. Ordinary `verify` accepts the committed
route marker for CI auditing. Release uses `verify --require-resolved`, which
fails closed unless the human-reviewed, release-eligible route (LGPL-2.1-only)
is recorded.
The Android CI job also extracts that ZIP and uses its standalone project with
NDK 27 to rebuild x86_64 `libsfraw.so`, then checks its SONAME, JNI and
recipient-marker exports, and 16 KiB `PT_LOAD` alignment. That automated result
is not a legal conclusion.


### Patch 0027: real OM System ordinary RAW compatibility

The verified CC0 files listed in `platform/common/tests/raw-specimens-cc0.json`
for OM SYSTEM OM-1, OM-1 Mark II, and Olympus E-M1 II are the ordinary camera
acceptance corpus. With the preceding audited 26-patch source, the two OM-1
files opened successfully but could not unpack; both file and memory routes
returned an I/O failure. The unchanged official 0.22.2 decoder could decode
all three. This isolated compatibility difference concerns terminal word
lookahead, not unsupported camera hardware or a JPEG fallback.

Patch 27 permits a bounded, deterministic zero-filled word lookahead but
checks real source-bit availability at every entropy-bit consumption.
No synthetic bit may be consumed, and the earlier metadata, checked predictor
arithmetic and work bounds remain intact.

Independent host comparison using the same pinned library and original decoder:
- OM-1 sensor SHA-256 `e76d36fd88a7559d30f4e93147ed9f09b3a4573578e311b53f767bdaf4857c31`,
  16-bit RGB `0cbad7b591b3e4cc3e2db73400c9b4d98d5a6b5824b97f15dc94a5853f47d55e`.
- OM-1 II sensor SHA-256 `c833242a92839771353e70a0f11620ce14f9b02f7c373f1217c2aa9c0845280c`,
  16-bit RGB `9eb4b4733aa757b2826e95344698c4818f802965582980d930e95c6324a1b933`.
- E-M1 II sensor SHA-256 `09630ade7c0b48dccb11bfb4c092580eac4d9423c380b975129ef700dcadf419`,
  16-bit RGB `01b055b0a06ccc8409ad91714c80b45db2a2d54a9b7d784d6bbdff0d447d2d04`.

All sensor arrays and downstream 16-bit RGB bytes matched the official ordinary
decoder. Both OM models decoded 5220×3912; E-M1 II 5240×3912. The entire patched
LibRaw static library was separately built with address and undefined-behavior
sanitizers. All three genuine images and 12 ordinary shortened copies
(1, 4, 64, 4096 bytes each) passed the actual acceptance/rejection regression;
the full sensor and RGB hashes also matched. LeakSanitizer could not execute
under the traced host environment and is not claimed. These are host results,
not an unconditional claim about all camera variations or a mobile performance
measurement.

The resolver verified exact 26→27 migration, fresh checksummed release archive
patching, and idempotent repeat configuration with the new 100-file manifest.
Use `AR_OLYMPUS_TEST_FIXTURES` to point the optional portable host test at the three
SHA-verified normal files. The originals remain immutable.


### Patch 0028: ordinary Canon EOS R8 CR3 arithmetic

The CC0 EOS R8 files `canon_r8.cr3` and `canon_r8_compact.cr3` in
`platform/common/tests/raw-specimens-cc0.json` are the two checked specimens.
The previous `crxDecodeSymbolL1` next-symbol calculation left-shifts a signed
negative difference (observed on the untouched ordinary RAW under UBSan).
The new expression takes the two's-complement difference, doubling and
magnitude in uint32 arithmetic, with a final unsigned right shift by one.
Its range fits the unchanged predictor's int32 parameter. No prediction,
compression or color model changes are made.

Linux x86_64 A/B, with the same input and full output geometry: the entire
6000 × 4000 linear RGB float32 result (288,000,000 B) matches the prior
production computation and the corrected sanitizer-enabled computation for
both files: `64ec4449ec2dba57f34bf2a45d862d7586ded90906006656d6b62eb146c5196b`
and `3465e3e5885a806b04fbc414b87bda01dfb77269674d578073b334bcfc1ec1f1`.
A half-length ordinary copy fails through the existing typed I/O path without
an output. This is evidence for the named ordinary specimens, not qualification
of every CR3 variant or an overall memory-safety claim; the old sanitizer
failure is recorded separately rather than suppressed.
