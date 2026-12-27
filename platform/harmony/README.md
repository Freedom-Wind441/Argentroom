# Argentroom HarmonyOS NEXT / 1.4.7 (46) engineering preview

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
original digest and cache parity. This is NOT a compiled/installed HAP.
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
