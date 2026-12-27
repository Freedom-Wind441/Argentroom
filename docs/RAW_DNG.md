# RAW color development

## Experimental indoor dual-illuminant DNG calibration

The legacy `AS_SHOT` mode remains the default (including all existing recipes).
Pinned LibRaw 0.22.2 selects a daylight ColorMatrix for a dual-illuminant DNG,
then independently applies the recorded camera-neutral gains. The explicitly
selected **Indoor DNG calibration · Experimental** mode tests the DNG single-
profile model instead: reciprocal-CCT interpolation of the two effective
camera calibrations, iterative camera-neutral/xy consistency, and either the
profile's normalized D50 ForwardMatrix or Bradford white adaptation. The code
accounts for the individual-camera Calibration and AnalogBalance, and applies
only a matrix to the already as-shot balanced samples before the unchanged
ACES-to-linear-ProPhoto ingress. It does not apply another white balance or
alter film chemistry, original samples, JPEG ICC/gain-map behavior or recipes.

Only a conventional three-plane, 2×2 CFA DNG with a verifiable IFD0 A/daylight
pair, positive as-shot neutral, compatible camera/profile signatures and the
actual pinned legacy matrix/gains is eligible. The explicit experimental route
also declines CCT extrapolation, daylight above 4500 K, nonconvergent white
points, distance from the Planckian locus above 0.012 in CIE 1960 uv, unsupported
profile variations and already-balanced/linear RAW. An unsupported request
returns the original legacy as-shot output, not an artificial color adjustment.
A localized camera output choice freezes this setting (or manual RAW scene WB)
at shutter time, persists it in the saved editable recipe, and leaves JPEG
alone. One can restore the original as-shot path at any point in the editor.
This is not a universal LED/mixed-spectrum correction or a guarantee of physical
film accuracy.

The specification and reference implementation of this color model are documented
in [Adobe DNG specification 1.7.1](https://www.adobe.com/support/downloads/dng/dng_sdk.html)
and [AOSP-distributed Adobe DNG SDK color specification](https://android.googlesource.com/platform/external/dng_sdk/+/refs/heads/android14-prebuilt-test/source/dng_color_spec.cpp).
The bounded first-party implementation is `dng_illuminant_profile.h`. Its host
regression constructs 16-bit synthetic CFA arrays from known patches, tests
positive controls with and without ForwardMatrix/analog calibration, and
requires byte-identical fallback and unchanged source bytes. No public RAW
sample files are redistributed. The optional mode is not the default and
physical target-phone performance/accuracy still requires same-scene evidence.
