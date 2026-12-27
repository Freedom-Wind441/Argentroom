# Native darkroom interaction system, 1.4.7 engineering
## Platform design
The Android editor remains native Android Compose/Material 3 and limited
source-backed frosted capsules; Apple and Harmony are original native shells,
not WebView replicas of Android. Each shell renders the same portable engine
when a platform runtime is available. Input/recipe/export state is separated
from adaptive presentation. Large displays get a resizable stock rail and
inspector surrounding the photo; phone windows use a small floating film /
develop / print selector and a distinct shutter. Motion conveys real state:
selection, preview transition, resizing and press. It never stands in for
progress; platform accessibility and reduce-motion settings control motion.

Reviewed reference code (not bundled wholesale):
| Repository | license checked | useful design / decision |
| --- | --- | --- |
| [Haze](https://github.com/chrisbanes/haze) | Apache-2.0 | real source layer blur; keep Android single clipped source already in the app to avoid large dependency / duplicated blur passes |
| [compose-shimmer](https://github.com/valentinilk/compose-shimmer) | Apache-2.0 | shared shimmer state and Modifier.Node, informative stage sweep rather than continuous loops per cell |
| [Pow](https://github.com/EmergeTools/Pow) | MIT | purposeful state-change transitions, spring press feedback; our native SwiftUI implementation uses original code and reduce motion |
| [SwiftUI Introspect](https://github.com/siteline/swiftui-introspect) | MIT | don't introspect private hierarchies; explicitly wrap UIKit UIScrollView for image zoom and pan |
| [Lottie iOS](https://github.com/airbnb/lottie-ios) | Apache-2.0 | scalable motion + reduced motion markers; avoid a multi-MB animation runtime for basic controls |
| [Silverphase iOS](https://github.com/akinal5765-byte/Silverphase/tree/0fbd13c30d6d05b872883d50369a09f9877d0ef1) | GPL-3.0-or-later (LICENSES.md) | workspace ruler/inspector structure; implement native original controls and maintain same core assets |
| [ArkUI Ace Engine](https://github.com/openharmony/arkui_ace_engine) | Apache-2.0 | official responsive native UI substrate. Use native layout and bounded system blur with low-memory opaque fallback |
| [ohos_glass_ui](https://github.com/HOSRookie/ohos_glass_ui) | no verified license in repository | visual/system API research only; no copying or redistribution |
| [Lottie-ohos](https://github.com/applibgroup/Lottie-ohos) | upstream license differs by project | Java/legacy Gradle implementation; not an ArkTS HarmonyOS NEXT dependency |

Official guidance: [Apple HIG](https://developer.apple.com/design/human-interface-guidelines/),
[Apple UIScrollView](https://developer.apple.com/documentation/uikit/uiscrollview),
[Apple accessibilityReduceMotion](https://developer.apple.com/documentation/swiftui/environmentvalues/accessibilityreducemotion),
[Huawei responsive multi-device UI](https://developer.huawei.com/consumer/en/doc/doccenter-multi-device/bpta-multi-device-responsive-layout/),
[Android Compose accessibility](https://developer.android.com/develop/ui/compose/accessibility).

Do not compare static design images as evidence of working code. Real simulator
proofs are attached to matching Apple Actions commits. The first Apple simulator
and unsigned device archive ran successfully, but its initial phone screen
showed too much empty space and an oversized unselected stock strip; the next
revision replaces that with an image-first workspace, genuine SwiftUI material
floating dock, independent camera, native zoomable canvas and resizable iPad
panels. Actual iPad and new-phone UI evidence is still required. Harmony's
native host N-API tests are not ArkUI visual or HAP proof; official SDK build
and a device remain required.
