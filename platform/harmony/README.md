# Argentroom HarmonyOS NEXT / 1.4.8 (47) engineering preview

The native Stage model, ArkTS/ArkUI application and N-API C++ library target
real ARM64 HarmonyOS, not an Android APK or a WebView. The app sources include
the system file/photo/camera picker, private original SHA preservation, actual
shared LibRaw scene-linear render with cached proxy, actual SDR decoder and
album-save authorization. Phone and tablet layout responds to view width; the
same editing state stays in the page. The export dock opens a separate settings
sheet with Fast/Exact and a real pixel ceiling; it performs no write until the
user presses Save. Encoder, platform confirmation and file-write feedback are
actual operation stages, not a fabricated percent. No broad
gallery/camera/network permissions. These ArkUI changes still require SDK/device
validation.

**Status:** host C++ + standard N-API path actually compiled and executed with
a real Sony A7 III RAW, two SDR film renders, full decode, cancellation,
original digest and cache parity, including physical portrait film rebate and an actual Sony RAW 645 frame with unchanged linear reference. This is NOT a compiled/installed HAP.
The official Huawei SDK is absent in the current Linux environment, so the
ArkTS compiler and on-device APIs have yet to be verified. Unverified features
must not be described as working on a Harmony phone.

## Native build (official CLI)
Follow [Huawei command-line build guidance](https://developer.huawei.com/consumer/en/doc/doccenter-deveco-studio/ide-command-line-building-app/).
Get the matching official Linux Command Line Tools with embedded HarmonyOS
SDK, agreeing to the developer terms through the authorized download center.
The documentation's SDK setup requires lawful access to the Huawei developer
download. Do not download unofficial SDK mirrors or place credentials in this repo.

    HARMONY_CLT_ROOT=/path/to/official/command-line-tools bash platform/harmony/build-hap.sh

The generated resource tree is ignored by Git; prepare-assets.py copies the
canonical optical assets/art/licenses with a per-file SHA manifest. The build
has one ARM64 ABI filter and no signing configuration. The provisional model
is API 26 compile / API 12 compatible and requires actual SDK/hardware
verification. An unsigned HAP is a build artifact; actual HarmonyOS side-load
requires appropriate developer signing/provisioning or an authorized distribution
process. The user's "HAPK" request is treated as a native HAP preview, not a
store upload. No unsupported file extension, fake signer or unsigned installable claim.

## Host N-API test
Compile shared portable CMake static libraries with AR_ENABLE_RAW=ON then
compile native_bridge.cpp with the official Node version-matched N-API header
as a local addon. See host-native-check.mjs. This exercises the same C++
callbacks/promise/cancel and image/RAW data path on Linux, not ArkTS/API/hardware.

### Colour / geometry boundary

The current source explicitly declares RGBA input order at PixelMap creation
(the documented default is BGRA), tags the actual encoded coordinates, and
rejects a returned pixel layout or geometry that differs. For a system-
reported standard JPEG sRGB, Display P3 or Adobe RGB (1998) colourspace, the
native bridge linearizes the correct transfer function and converts to ROMM
without an intervening sRGB clip. Unrecognized JPEG colourspaces use the real
OS SDR conversion; other SDR formats keep their established path. See the
official [Image Kit PixelMap API](https://developer.huawei.com/consumer/en/doc/harmonyos-references/arkts-apis-image-pixelmap/)
and [InitializationOptions](https://developer.huawei.com/consumer/en/doc/harmonyos-references/arkts-apis-image-i/),
and [CSS Color 4](https://www.w3.org/TR/css-color-4/) for the standard primary
and transfer-function definitions. This is not a general arbitrary-ICC or
HDR-output promise.

The actual portable C++ test compared two wide encodings with independent
double-primary / float-ingress rendering: Display P3 differed by one 8-bit
code in 1 of 49,152 output bytes, Adobe RGB by zero; the existing sRGB path
was byte-identical through both entry points. Linux N-API repeated the true
three-color render and rejected an unsupported encoding. An actual licensed
Sony ARW rendered through physical 645 with unchanged linear reference and
original digest. These tests do not run Image Kit or prove its actual ICC
handling on a device.

JPEG EXIF orientation is applied to the pixel grid before film development,
not merely to an Image widget; the metadata mapping host test passes all
eight numeric and named orientations and default cases. The exact same
code runs through real asynchronous PixelMap transforms when compiled with
the official SDK. The actual SDK's orientation behavior must still be
checked on rotated JPEG fixtures.

Image Kit supports embedded previews of certain camera RAWs from API 22
([official decoder guide](https://developer.huawei.com/consumer/cn/doc/harmonyOS-guides/image-decoding/)).
The app admits only recognizable raster file signatures to the SDR path;
a known raw filename or ambiguous container instead uses genuine LibRaw,
without automatically falling back to an embedded thumbnail. Actual host
header tests passed six licensed camera files, each with the real name,
opaque URI and misleading .jpg name. Ordinary TIFF/unknown containers may
need an explicit future identification route; they are never silently
converted to a mislabeled RAW preview.
