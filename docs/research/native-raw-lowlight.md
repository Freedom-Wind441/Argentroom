# Respect the real settled low-light AE state in flash-off native RAW

The normal Camera2 native RAW mode is still experimental and not enabled
by default. The native maximum mode and normal mode share the real
Camera2 ownership lane. Previously its meter accepted only AE CONVERGED
or LOCKED. A HAL which reported FLASH_REQUIRED would wait the entire
3.5 second native 3A watchdog and never expose, even when the user had
explicitly chosen flash off. Android's official Camera2 state contract
defines FLASH_REQUIRED as a good settled set of AE values for which
more light is recommended. It is not AE SEARCHING or PRECAPTURE.
See [CameraMetadata](https://developer.android.com/reference/android/hardware/camera2/CameraMetadata)
and [same-frame CaptureResult AE contract](https://developer.android.com/reference/android/hardware/camera2/CaptureResult).

The independent adapter now requests explicit FLASH_MODE_OFF when the
device offers the key. Accept a FLASH_REQUIRED meter result only with
actual AE_MODE_ON, affirmative flash-off evidence (reported flash mode
OFF; or request OFF plus a known non-fired flash state; or no actual
flash hardware), and no contradictory flash request, actual mode or
FIRED/PARTIAL state. Unsupported/missing diagnostic values cannot
guess the NEW low-light path. Ordinary converged/locked neutral
metering remains compatible with old HALs that omit diagnostics.
Existing focus/AWB, actual physical optic, full raw geometry,
timestamp, CFA, DNG sealing, memory and cancellation gates remain.

A still is never verified solely from the earlier metering result.
If the new low-light admission was used, its calibrated same-frame
metadata must again confirm settled AE and flash off (including a
genuine newer CONVERGED result). Contradictions or an unverified actual
still keep its genuine private DNG and do not create a public develop
queue. Nonzero hardware EV still needs exact rational compensation for
the logical and any independently used physical capture metadata.
There is one RAW exposure, no automatically fired flash, no extra
retake and no hidden JPEG. The optional capture receipt and successful
camera message explicitly say that the actual still recommended extra
light with flash off when that is truly reported. Missing old evidence
stays absent; do not infer scene brightness or claim noise/blur fixes.

The complete native maximum/normal Camera2 package, including the real
metadata, staging and exposure implementation, compiled locally
against Google's Android35 platform-35_r02 official SDK archive
(SHA-1 0bb560a90a7a2cbd0dd8348224d518b638fe7949; extracted android.jar
SHA-256 4566663c3876e022b4fa4ced8c8697c4ab1688267f090114fd92d027b32e619b).
Five new pure state/contradiction/same-frame regression tests and all
five original hardware-EV tests actually passed with official SDK
constants (10/10), including requests and actual physical index
mismatch. The compiled complete Camera2 package SHA-256 was
8db886495420b86cbd65ef6aedcefeaa07debbcaddbce717accf52ae7aada310.

The previous native-exposure parent had actual Android whole-app build
and 64/64 targeted tests (run 52201124723). The new app-level real CC0
DNG queue/retain and actual Compose 2× text receipt assertions are
added for the next normal Android evidence run. Those new app-level
assertions have not yet executed: Maven Central is temporarily rate
limiting the Android evidence job. The new ref is dispatch-only during
this pause. No device/HAL, flash firing, phone speed, scene color
improvement or universal maximum-pixel support is claimed.
