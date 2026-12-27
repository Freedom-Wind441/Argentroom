# Argentroom for iPhone and iPad — native development preview

This is the native SwiftUI/UIKit/AVFoundation application, not an Android
compatibility layer. It shares the canonical film resources, LibRaw and C++
spectral renderer with Android. It supports genuine RAW import from Files,
local photo access, private originals, scene-linear non-destructive processing,
on-device JPEG export, and a versioned portable darkroom project. Native
viewfinder format selection and high-resolution export are capability- and
memory-bounded; physical camera validation is still required.

The iPad workspace adapts to portrait, landscape and compact windows, preserving
one editing state. Its contact sheet uses real same-original film renders,
an adjustable visual comparison loupe and explicit application of a selected
film. The print highlight expansion control uses the actual selected paper's
optical table, not display HDR; reversal and unsupported silver paper routes
do not activate it. Earlier native recipes without that field remain off. These are preview prints, not full-resolution final exports.

## Build

Use Apple Xcode with the iOS 17 or later SDK, XcodeGen, CMake, Ninja and Python 3.
From repository root, run:

    bash platform/apple/prepare-assets.sh
    bash platform/apple/build-native.sh
    cd platform/apple
    xcodegen generate

Open Argentroom.xcodeproj, select an iPhone/iPad simulator and build the
Argentroom scheme. The native build targets arm64 Apple Silicon simulator and
arm64 device SDKs. A generic device archive built with
CODE_SIGNING_ALLOWED=NO is an **unsigned development artifact**, not a directly
installable app. Use your own authorized provisioning and signing before
installing it on a physical device. Do not put signing credentials in this
repository.

## Evidence and limits

The separate native development branch CI performs actual iPhone/iPad simulator
tests and an unsigned arm64 device archive. Its fixtures are pinned to public
CC0 camera files, downloaded only during tests. Verified sample support is not a
promise of every camera, compression, transfer function or future phone.
The 24 MP RAW decode ceiling is a conservative current preview limitation.
Camera sensor capabilities, memory/thermal limits, frame rate and absolute
film-color accuracy on physical devices remain unverified.

The Android formal release remains the authoritative installable APK. This
preview must not be distributed as a signed iOS release accidentally.
