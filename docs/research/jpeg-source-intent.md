# JPEG source interpretation

JPEG/R Ultra HDR contains a real SDR base and a gain map. Android and
Google's reference libultrahdr describe these as separate authored
renditions. They do not restore a sensor RAW exposure. Regular JPEGs
contain no such separate highlight information.

- https://developer.android.com/media/grow/ultra-hdr/display
- https://developer.android.com/reference/android/graphics/Gainmap
- https://github.com/google/libultrahdr

The gallery editor should expose the SDR-base / HDR-reconstruction choice
only for a compatible actual gain map. It is a per-source recipe field
(the existing captureJpegBaseOnly serialization), not a portable look.
The input is never changed on disk. An unsupported gain-map base/gamut
cannot be reconstructed by first clipping/converting it to sRGB and then
applying its original per-channel gain in the wrong RGB coordinates.
Actual decode evidence travels with the immutable decoded source, including
the disk-proxy cache's versioned flags. Stale or unrelated source evidence
does not authorize an HDR input choice.

Two original Pixel 6 Pro 4080×3072 Display P3 Ultra HDR images are external
test fixtures, not bundled product images. Attribution: Mishaal Rahman,
**CC BY 4.0**, https://github.com/MishaalRahmanGH/Ultra_HDR_Samples, exact
commit de109721ca479b2b0f31cc709e70b614531b413f. Files under Originals:
Ultra_HDR_Samples_Originals_01.jpg and Ultra_HDR_Samples_Originals_05.jpg,
SHA-256 b52c5f4b9f7c8e831ebe78c3338d6ed1b9a4d3aa4b6c30be7a1851294e094403
and 9db9e5476c9075dfcdb2ba88843c3f81ceba1b515db2ad7cef415828026ba852.

## Why a universal JPEG-to-RAW tone curve is not justified

An SDR JPEG already includes the camera's white balance, tonal rendering
and possibly local enhancement. The sRGB inverse transfer function
recovers linear display-referred intensities, not lost scene radiance.

Two public Google HDR+ paired scenes, actual native 12.29 MP LibRaw
linear RGB and ICC sRGB JPEG, were examined. The interior sample has a
substantially narrower JPEG field of view and first required approximate
registration (about 2.1×); the other outdoor sample is almost aligned.
Registered luminance correlation was 0.86 and 0.94, respectively; median
JPEG-vs-RAW relative exposure was -0.042 EV and +1.279 EV. These are
relative source measurements, not calibrated color errors or device data.

Actual shared-engine Velvia 100 and Portra 400 renders on the registered
sources exhibit differences in already-encoded shadow contrast and hue.
Existing opt-in scene-latitude shadow recovery modestly improved dark
regions in the examples (interior Velvia absolute dark-region RGB
difference 0.0855 to 0.0730), but did not recover missing color or detail.
Other exposure choices improved one look and worsened another. No global
inverse curve, WB override or color compensation is justified; retain the
verified former default and the existing artistic shadow controls.

## Narrow legacy JPEG/R repair

The two real originals were first tested using Android 15 Robolectric's native
BitmapFactory. The 512-pixel decode actually omitted their gain maps, despite
the authored P3+gain JPEG container. Do not interpret that result as proof of
a regular SDR image or fabricate a gain raster. Google libultrahdr v2.0.2
(commit e5f5a022fe96fc4dc2ee35c19f733a50df807abe) successfully decodes both
originals: the true 1020×768 grayscale gain raster and maximum gains are
6.30596 and 4.61162, with gamma 1, zero offsets and useBaseColorSpace=true.
The reference full linear RGBA-half decode has 18,862,156 and 1,934,298 RGB
values above 1.0 respectively; it is not a calibrated scene RAW.

The local fallback is deliberately narrower than the Android framework: one
explicitly declared SDR primary + one bounded grayscale gain JPEG, unique
MPF, exact outer boundaries and explicit gain length, one scalar XMP
metadata set, no alternate ISO data, embedded gain ICC, array fields, DTD or
entity expansion. ICC-bearing primaries are accepted only if recognised as
standard Display P3 before AND after actual BitmapFactory decoding; plain
non-ICC sRGB is also allowed. This is not a general MPO/ISO-21496 parser.
The compressed source must have a known length no greater than 24 MiB, sufficient
remaining heap, successful single-open exact EOF snapshot, and unchanged own
bytes for both primary and auxiliary decoding. No independent provider reads
are mixed. The existing base-only and framework gain-map routes retain prior
behaviour; unknown, malformed, incompatible or oversized sources with missing
gain are identified as unsupported, not `reconstructed`.

Independent numerical oracle: full 4080×3072 libultrahdr linear P3 RGBA-half
output transformed by the standard P3-D65 → XYZ, Bradford D50 adaptation,
XYZ → ROMM RGB matrix. Use 12 spatially distributed, low-variance 11×11
reference patches per image, compare all 36 RGB channels to the real 512-edge
Android pipeline. Libultrahdr uses Shepard interpolation; Android's existing
gain compositor uses bilinear. Independent Pillow DCT sample/bilinear and
pure scalar inverse transfer predicted mean relative errors 0.39% and 0.56%,
max 1.62% and 1.44%. The host test requires <4% mean and <12% worst local error
for platform decoder differences, not fake byte identity. A true mirrored
quarter-turn is separately a strict bit-exact oracle. Original source SHA-256
is checked before and after; malformed length, gain metadata and truncated data
must not install a gain plane. No new mobile dependency or model is packaged.
