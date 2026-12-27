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
