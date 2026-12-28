# Source-local metering (independent research candidate)

The eleven existing metering methods and default center-weighted mode stay
unchanged. This candidate adds two opt-in methods:

* **Adaptive matrix** estimates relative scene exposure from the full
  scene-linear source. A maximum 7-zone partition per axis covers remainder
  pixels, uses robust log-luminance zone statistics, modest central weighting,
  downweights isolated extremes, and limits excessive bright-tail gain.
  This is a transparent exposure estimator, not a claim to reproduce a
  particular manufacturer's proprietary AE.
* **Point · middle grey** selects a small local area of the upright source,
  trimmed in log luminance. It controls the film development exposure rather
  than replacing sensor AF/AE, exposure compensation or RAW input WB.
  A bright area deliberately chosen as the middle-grey target can yield a
  negative gain; artistic compensation remains independent.

The camera freezes the admitted focus position, confirmed zoom and gate,
then measures the decoded original before film exposure. Preview/capture
orientation is reconciled in quarter turns; front preview and front
capture are mirrored. Unsupported or stale geometry is rejected, not
announced as a successful spot reading. The editor samples the same
registered source ROI as its original-reference picker, never a rendered
film or a border. Both paths store a bounded EV in the source recipe.
The editor can re-meter explicitly. A later crop/rotation preserves this
measurement even when the old point leaves the crop; it is a prior
exposure decision rather than a continuing tracking point. Look paste and
batch sync never transfer the source's measured exposure to a different
photo. Neutral/default historical recipes omit the new optional anchor.

The new native parameters extend the in-tree C ABI. Rebuild all native
clients against the same headers. The locked gain is consumed at the old
pre-crop auto-exposure stage; manual compensation and physical film
settings are unchanged. A spot with missing or out-of-range data cannot
silently render as a valid measured spot. Platform-specific portable
project mappings should remain conservative until explicit support for
these source-local anchors is implemented.

## Host evidence

Using the production C++ engine under the same Linux compiler configuration
and decoded real public Google HDR+ DNG source regions, the old and new
engines produced **20 exact legacy outputs (7,745,640 bytes)** across
Velvia 100 / Portra 400, five old methods and full/preview rendering.
No camera hardware or mobile performance result is implied.

In a synthetic centered bright-window scene, the old center / matrix
returned −1.265 / −1.303 EV; adaptive matrix returned +0.058 EV. A uniform
18.4% field remains at 0 EV and an all-black field returns 0 EV.
Two public real scene-linear RAW samples, each 12.29 MP, measured
−0.337 / +0.689 EV in adaptive mode. The respective center-weighted
measurements were −0.884 / −0.224 EV. Native host runtime was approximately
43–56 ms per sample, not a phone measurement.

The committed native test checks old and new gain invariants, actual
whole, preview and 10 band renders (live/frozen output equality), crop
and rotation lock, and failure for missing/nonfinite/stale locks.
The focused JVM test uses the actual engine LinearImage buffer and
point implementation, including the deep crop, quarter turn, cancellation,
invalid inputs, hot pixels, bounded EV, and unchanged source bytes.
Android-specific recipe and actual Compose picker proof are tracked
separately; mobile camera FOV, front mirror and capture timing remain
unverified on physical devices.

No fixture photos, private user data, APK, signing material or binary
such as JVM test jars is added to the repository.
