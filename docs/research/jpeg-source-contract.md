# JPEG source contract and actual gallery round trip (research)

## What this changes — and does not change

Android 14/15 exposes Gainmap's numerical coefficients, but
`Gainmap.getGainmapDirection()` and `getAlternativeImagePrimaries()` only
exist from API 36. The old file-decoding path consequently could apply a
framework-decoded alternative-gamut or backward-direction gain map in the
base's gamut, because the existing API-36 guard was unreachable. An actual map
is insufficient to establish the colour contract on API 34/35.

The narrow older-API path now requires a bounded, common compressed snapshot
for a declared JPEG/R; the primary and auxiliary must be the exact unique MPF
pair, with actual complete JPEG marker boundaries. It accepts the previously
verified scalar legacy XMP contract, or v0 ISO 21496-1 metadata with a valid
numerical layout, forward SDR-base direction and an explicit base-gamut flag.
Ambiguous, unknown versions/directions, alternative primaries, conflicting
legacy metadata, extended auxiliary models and unknown/unbounded source
length fail conservatively. File metadata alone is **not** a gain decode:
a native readable gain plane (or the previously verified narrow legacy
grayscale repair) is still required. ISO-only gain reconstruction is not
invented when the native codec omits it. Incompatible inputs continue with the
colour-managed primary and a visible unavailable-HDR message. API-36 native
direction and primaries guards remain unchanged; known in-memory gain maps
retain their existing path. Ordinary no-map JPEGs incur no extra full source
copy or extra decoder. Previous disk proxy format keys are invalidated; refusals are not persisted, since snapshot/heap refusal may be transient.

Reconstruction for development always uses the full gain `W=1`, not screen
brightness or display HDR headroom: display transfer is a distinct use of
the image. The new test changes display-capacity declarations on an actual
gain plane, checks identical input FP32 values, and is not an assertion
about a physical screen. No change to SDR colour math, film simulation,
scene WB, stock, exposure, capture, signing, APK ABI or supported export
dimensions.

## Reproducible evidence and provenance

* The two actual Pixel JPEG/R originals from
  [Mishaal Rahman, Ultra_HDR_Samples](https://github.com/MishaalRahmanGH/Ultra_HDR_Samples/tree/de109721ca479b2b0f31cc709e70b614531b413f/Originals),
  CC BY 4.0, have the same pinned SHA-256s as
  [jpeg-source-intent.md](jpeg-source-intent.md). No image is committed.
* [Google libultrahdr v2.0.2](https://github.com/google/libultrahdr/tree/e5f5a022fe96fc4dc2ee35c19f733a50df807abe)
  is built solely for the research fixture generator, with ISO metadata
  enabled and legacy XMP writing disabled. The exact upstream source archive is
  SHA-256 `5a7b6347a4a32c6936b81392cd6394250649380202f86c8214042aa645cc385c`.
  This does not add a runtime dependency. The actual encoder repacks both
  original primary and auxiliary compressed JPEGs without re-encoding;
  complete SOS-through-EOI scan hashes are unchanged. It also writes a true
  alternate-sRGB-gamut container from the original P3 image, attaching the
  repository's existing licensed sRGB ICC profile to the gain JPEG. The
  intentionally altered backward-direction marker fixture is a rejection
  test, not an authored reverse-HDR photograph.
* Two actual ordinary JPEGs from Hasinoff et al., *Burst photography
  for high dynamic range and low-light imaging on mobile cameras* (ACM TOG
  SIGGRAPH Asia 2016), [Google HDR+ scientific dataset](https://hdrplusdata.org/dataset.html)
  CC BY-SA 4.0, 2017-10-23 result set:
  `0006_20160727_200154_366/final.jpg` (3036×4048, SHA
  `b115870ca7b9b9607c1b5266fea4e3f29e3cceefb9ed6833cd48bfa2ddee8137`) and
  `0043_20160825_193900_964/final.jpg` (4048×3036, SHA
  `2b5a500bcd7d37ec9d20e748eb9f824116d77d6e9ae79c2c17eae3dacf689c0a`).
  The source bytes are not re-encoded before development. Artwork and
  original/derived photographs are never uploaded with the numeric logs.
* The isolated workflow rebuilds the **exact production CMake C++ source
  list and spektra_jni.cpp** for x86-64 JNI CPU filesystem assets, not a
  fake renderer. The test uses real Android 15 native bitmap codecs in
  Robolectric, real non-destructive recipe storage, original-URI import,
  cold and warm disk proxy read, real JNI preview and native allocation,
  then the actual library batch-export path and MediaStore writer using
  file-backed test providers. The only platform substitutes are storage
  providers and unavailable AndroidBitmap native ingress (the production
  color-managed fallback is used). Neither x86-64 code nor test signing is
  distributed. The test records actual source opens, elapsed times, hashes,
  render dimensions and publication. Absolute host performance does not
  predict a phone. No physical Android device, GPU acceleration, screen
  brightness or cross-device camera result is claimed.
* The local production host JVM smoke test has already rendered one
  previously derived real JPEG 360×488 linear sample twice through the
  actual Kotlin/JNI allocation and optical renderer with 138 actual
  installed profiles; both output SHA-256s were
  `b61c832b2d1b838c2643859281e3094ab82ef08878b37fc0a048a159bb602fb2`.
  The two measured host renders were 268 and 187 ms. This is not the full
  Android import/export proof, which is tested separately by the workflow.

The official Android Ultra HDR format specification is
https://developer.android.com/media/platform/hdr-image-format and the native
Gainmap API is https://developer.android.com/reference/android/graphics/Gainmap .
The ISO version/flags and bounded fraction layout were confirmed against
the actual upstream libultrahdr gainmapmetadata implementation and generated
containers, not derived from the API-36 getters alone.
