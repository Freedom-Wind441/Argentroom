# HEIC primary metadata probe · v2

Independent research for Argentroom at `4f6f6d3dd6c761ddb9653368e2b13abfa9818323`.
Only `heif_probe.h` and `heif_probe.c` form the C11 component. There are no codec,
Apple SDK or network dependencies in it. v2 is linked into the independent
Apple HEIF decoder experiment through the app's bridging header, with no
production invocation or automatic decoder switch. No signing or release
changes. No third-party source or camera files are included.

## Contract for the Apple lead

Call `ar_probe_heif(bytes, length, &receipt)` on the complete immutable input
after checking the byte cap, with separate output storage. The parser uses
borrowed spans for the call only. A 0 result clears all fields and rejects this
path, including unsupported features. A 1 result reports structural evidence.

* `primary_id` comes from pitm. Never treat it as a zero-based ImageIO index or
  subtract one. Check ImageIO's primary separately on the **same bytes**.
  Width and height report ispe before transforms; v2 also reports the exact
  validated clean aperture and quarter-turn item declaration. The 128×64
  ispe charts have a 128×32 clean aperture. Compare like coordinate spaces.
  A rotated-primary chart retains identical compressed payload and independently
  decodes to 64×96 with the original red below gray.
* Depth is the coded declaration checked against pixi, hvcC and the HEVC SPS
  (including every grid tile). The host fixtures also verify decoded levels.
  A receipt alone cannot prove ImageIO returned enough precision. A high-depth
  source with an 8-bit proxy must remain unsupported for a precision claim.
* Colour uses only the primary's associated nclx with VUI conflicts rejected.
  P3 means D65 primaries 12 with transfer 13. PQ and HLG report transfer
  declarations 16 and 18 on 10-bit sources. Inspect the numeric fields for
  primaries, matrix and range. ICC-only and missing colour stay unknown.
  ICC size/signature are checked, no ICC transform or profile-name inference.
  v2 returns a bounded offset/length of the original ICC bytes in the same
  immutable input. The explicit Apple experiment verifies actual decoder
  profile identity against those bytes, rather than assigning a new tag.
  Unsupported combinations stay unknown or reject. More than one associated
  colr rejects, even when the pair could be legal.
* Apple requires an exact NUL-terminated auxiliary URN, an auxl from that
  image to the primary and a monochrome image. ISO requires the tmap brand,
  version-zero item metadata with bounded rational checks, an altr preferring
  tmap to the primary and a dimg pair ordered [primary, gain]. The Samsung
  URN alone cannot trigger ISO. Alpha is a separate flag.
* No recognized map is **inconclusive**. A tagged base may have a map.
  Never promote an unknown, conflicting, unsupported or unverified result to
  a safe SDR/HDR decision. No reconstruction, headroom estimate, authenticity
  guarantee, colour transform, validation of XMP/MakerNotes or decoding of
  slice entropy. Internal codec corruption beyond the inspected headers may
  still pass. Independently validate the decoder result, colour management,
  opacity, pixel budget and actual precision before any ingest change.

Apple DocC introductions checked for iOS are
[primary index, 12.0](https://developer.apple.com/documentation/imageio/cgimagesourcegetprimaryimageindex(_:)),
[Apple HDR auxiliary, 14.1](https://developer.apple.com/documentation/imageio/kcgimageauxiliarydatatypehdrgainmap),
[ISO gain map, 18.0](https://developer.apple.com/documentation/imageio/kcgimageauxiliarydatatypeisogainmap)
and [CGImage.contentHeadroom, 18.0](https://developer.apple.com/documentation/coregraphics/cgimage/contentheadroom).
On iOS 17 the latter two cannot be required. Compare the first two with this
independent evidence. Any future iOS 18 checks need availability guards.
The limited opt-in experiment calls the classifier, then independently
checks actual ImageIO primary bounds, bit precision, decoded profile and
recognized HDR/alpha. A refusal does not change the old decoder or source.
Neither structural acceptance nor missing map metadata proves HDR absence.
Actual Apple toolchain and physical-device testing remain separate evidence.

## Supported subset and costs

* Single still-image meta, pict handler, heic/heix and mif1 brands, one mdat.
  Explicit 32/64-bit box lengths, 16/32-bit item IDs, one ipco and one ipma
  with 7/15-bit property indices. Only local single nonempty nonoverlapping
  extents in mdat or idat. No zero-sized boxes, protected items or URLs
  referring outside the file.
* hvc1 and one-level grid only. Single-layer, single IDR slice with 4-byte
  length, one VPS/SPS/PPS set, IDs zero. SPS subset through VUI colour fields.
  Custom scaling lists, PCM, predicted reference sets, unsupported properties,
  extra tracks, AVIF, mixed or 12-bit channels, ambiguous references and
  unknown auxiliaries can reject valid files. No general conformance claim.
* 128 MiB input, 4 MiB meta, 4096 visited boxes, 512 items, 1024 properties,
  16 associations per item, 2048 reference edges, 1 MiB ICC, 8192-byte
  hvcC and 2048-byte parameter-set RBSP limits. Edges ≤16,384, each image
  ≤64 MP, padded grid ≤80 MP, total coded ≤128 MP. One fixed-size heap
  context, bounded stack, no recursion. Linear lookups and pairwise overlap
  tests are capped by the item and edge limits. CLI additionally reads the
  bounded file into memory. These caps are for inspection only.

## Reproduce from repository root

Use Python 3 without optimization so test assertions run. The first block is
offline and uses the repository's hash-pinned, CC0 HEIC materializer.

```sh
python3 platform/apple/prepare-test-heif.py
cd tools/heif_probe
mkdir -p build
cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic heif_probe.c probe.c -o build/probe
build/probe ../../platform/apple/ArgentroomTests/Fixtures/p3-primary-second.heic
python3 test.py build/probe
```

For the optional extended suite, use an isolated Python environment with
pillow-heif 1.9.0 and Pillow 13.0.0 on little-endian Linux. This creates new
10-bit neutral signal charts with x265 and downloads two public camera files
by fixed revision with SHA-256 checks. The script decodes the known originals
and their auxiliary images using libheif/libde265. It checks exact adjacent
codes 512–519. It never decodes the mutation corpus. The charts test signalling
and precision only. Neutral steps cannot demonstrate gamut or display luminance.

```sh
python3 fixtures.py build/extra
python3 test.py build/probe build/extra
cc -std=c11 -O1 -g -fno-omit-frame-pointer -no-pie -fsanitize=address,undefined \
  -fno-sanitize-recover=all heif_probe.c stress.c -o build/stress
ASAN_OPTIONS=quarantine_size_mb=32:detect_leaks=0 build/stress \
  ../../platform/apple/ArgentroomTests/Fixtures/*.heic build/extra/*.heic
```

The Linux sanitizer command disables leak detection for traced hosts. This
is deterministic mutation testing, not exhaustive or coverage-guided fuzzing.
The CLI exits 0 for a receipt, 1 for rejection, 2 on usage, I/O or size errors.

## Reference trail

* [ISO/IEC 23008-12](https://committee.iso.org/standard/89035.html),
  [H.265](https://www.itu.int/rec/T-REC-H.265),
  [H.273](https://www.itu.int/rec/T-REC-H.273),
  [ISO 21496-1](https://www.iso.org/standard/86775.html).
  Public references and implementation evidence only. No assertion of
  certification against paid ISO texts.
* [libavif read.c](https://github.com/AOMediaCodec/libavif/blob/5fe987bb5a79625e084b92675b7f4193a3ad815e/src/read.c#L2260)
  and [ordered references](https://github.com/AOMediaCodec/libavif/blob/5fe987bb5a79625e084b92675b7f4193a3ad815e/src/read.c#L5824)
  were consulted for tmap semantics. libavif handles AV1. libheif can
  independently decode HEIC on the host. Neither is linked or vendored.
* [Apple HDR](https://developer.apple.com/documentation/appkit/applying-apple-hdr-effect-to-your-photos)
  and [WWDC24](https://developer.apple.com/videos/play/wwdc2024/10177/).
  Public files are [Apple auxiliary](https://github.com/johncf/apple-hdr-heic/blob/e64716c29abc91a3b40543d7c47fb0f526608982/tests/data/hdr-sample.heic)
  and [ISO tmap with Samsung auxiliary](https://github.com/bigcat88/pillow_heif/blob/40f34d4f14516c958334044321c1472c33b4e817/tests/images/heif_special/aux_YCbCr.heic).
  Their EXIF model strings are provenance hints only.
