# HarmonyOS NEXT preview — public SDK/API audit
The target is a native Stage HAP, ARM64 only, not a wrapper or Android APK.
The official Huawei DevEco Linux CLI requires normal account authorization at
the Huawei developer site. The account flow was attempted; human verification
has not completed, no authorized SDK files are available here. Do not bypass
the challenge. The publicly documented OpenHarmony 6.1 SDK and SHA endpoints
on Huawei Cloud returned HTTP 403 from this environment. OpenHarmony is a
separate platform: even a compatible OpenHarmony build would not establish a
working Huawei HarmonyOS NEXT HAP. No HAP has been created.

Static API verification used the official OpenHarmony interface_sdk-js mirror
(master declarations, not a substituted compiler or proof of availability
on each target firmware). API declarations and respective fetched blob IDs:
- `@ohos.app.ability.appManager` 7eef130827b5d91b99dd8b6abeaf71d4c3c703d6:
  getAppMemorySize reports maximum process allocation MB, NOT current free
  RAM; use conservative half budget and native admission; isRamConstrainedDevice
  supports the appearance fallback.
- `@ohos.multimedia.cameraPicker` c4488905e77832426ed5de8fc9a5282af8dd41a0:
  provide an existing writable sandbox saveUri to prevent automatic public
  camera-JPEG publication. After the actual picker returns, verify/copy the
  original privately, then discard only our capture temporary file.
- `@ohos.file.photoAccessHelper` 85adc54d5a92a9927af078d0c09447936cb0a2db:
  showAssetsCreationDialog returns URIs with explicit write permission,
  empty when declined. App must write actual image data. A sandbox source
  may not offer system preview; app previews before opening the dialog.
- `@ohos.multimedia.image` a46b26d88ba31e1bfc3de5e5abd54c1899af88ea:
  applyColorSpace transforms pixel colors, setColorSpace only labels;
  readPixelsToBuffer uses actual pixel-byte count; getBytesNumberPerRow
  verifies row stride; RGBA rows are compacted only when sizes establish
  padding. packToFile for PixelMap is API11 dynamic, avoiding an extra whole
  JPEG memory buffer. This remains SDR; do not claim HDR or RAW through
  ImageSource.
- `@ohos.file.fs` 9e779791294df4381e1c2c0e84972d107fbfd5bd: asynchronous
  copyFile(fd,fd) with native image encoding to sandbox, size check before
  save success. No original overwritten.
- `@ohos.file.fileuri` a1719d63406c47258ce99c4ac9889efc5eb9a617:
  use FileUri and getUriFromPath, not invented URIs.

Sources: [official interface mirror](https://github.com/openharmony/interface_sdk-js),
[Huawei command-line build](https://developer.huawei.com/consumer/en/doc/doccenter-deveco-studio/ide-command-line-building-app/),
[OpenHarmony official release notes](https://gitee.com/openharmony/docs/blob/master/zh-cn/release-notes/Readme.md).
Continue to require exact official SDK compile and real UI/save/picker/device
verification; host Node N-API and shared engine tests are independent evidence.

Host N-API tests now also verify actual four tonal controls + selected print
changes pixels, idle RAW proxy release and exact genuine RAW regeneration.
The 34 original art assets plus the 105 new flat package studies are copied
without alterations (with existing Portra 800 push aliases); all 125 films
and 13 papers/print stocks resolve actual catalog artwork.

### Additional lifecycle and memory audit

- [Huawei image decoder guide](https://developer.huawei.com/consumer/en/doc/harmonyos-guides/image-decoding/)
  states that the Image component manages displayed PixelMaps; manual release
  is reserved here for superseded maps that never became visible. Cancellation
  and page-lifetime tokens guard asynchronous state publication.
- [Huawei document saving guide](https://developer.huawei.com/consumer/en/doc/harmonyos-guides/save-user-file/)
  documents DocumentViewPicker save URIs with temporary read/write access.
  The explicit original-copy route streams and then verifies SHA-256. Camera
  snapshots are retained in a separate app-private directory instead of
  being removed as disposable import snapshots.
- [Huawei focus controller guide](https://developer.huawei.com/consumer/en/doc/harmonyos-references/arkts-apis-uicontext-focuscontroller/)
  documents UIContext focus clearing. Phone film-search focus now gives the
  catalog layout room, rather than letting preview/dock occupy all screen.
- The actual Node N-API host test now avoids rebuilding and copying the
  already-shown linear RAW reference during recipe-only changes. For the
  1500×1000 Sony proxy, this omits 6,000,000 bytes on each bridge transfer;
  the developed RGBA output matched byte-for-byte. This is not a Harmony
  device RAM or timing measurement, and the ArkTS UI still requires the
  authorized Huawei compiler/device.
