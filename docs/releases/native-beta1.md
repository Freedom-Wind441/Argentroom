# Argentroom 原生多平台 Beta 1

这是 iPhone / iPad 与 OpenHarmony 的**原生开发预览**，不是 Android 正式版或商店发布。两个预览包均真实编译，来自同一个固定源码提交；未经过实体 iPhone/iPad 或华为 HarmonyOS NEXT 设备安装验证。

| 文件 | 平台、状态 |
|---|---|
| Argentroom-Apple-native-v1.4.8-beta.1-UNSIGNED.ipa | iOS / iPadOS 17+，ARM64，iPhone/iPad 双设备族，未签名。需使用自己的合法 Apple 开发者配置/签名后才能安装；不能直接装。 |
| Argentroom-OpenHarmony-API26-native-v1.4.8-beta.1-UNSIGNED.hap | OpenHarmony **API 26 Beta 26.0.0.38**，ARM64，未签名。不是已经签名或验证可安装的华为 HarmonyOS NEXT 包；请勿直接当作 NEXT 安装包使用。 |
| Argentroom-native-beta.1-source-compliance.zip | 原生预览的源码对应关系、完整第三方源码/许可及 LibRaw relink 材料、二进制 SHA-256、验证记录和编译/签名说明。非安装文件。 |

两个包内实际版本均为 **1.4.8 / 47**；`native-v1.4.8-beta.1` 是独立多平台预览标签，不占用 Android 稳定版版本号。Android 用户仍请使用 [正式稳定版](https://github.com/zy839971925-zyy/Argentroom/releases/latest)。本预览不提供 Android APK。

## 已实现

- 共享物理光谱显影引擎、真正的 LibRaw RAW 解码、125 种胶片与 13 种相纸/印放材质、原始素材保留与原片对照，不是简单 LUT 滤镜。
- SwiftUI/UIKit/AVFoundation 原生 iPhone/iPad 工作室，支持系统文件导入、响应式工作台、试片、非破坏式显影及独立项目；ArkUI/ArkTS + ARM64 N-API 原生 OpenHarmony 工作室、导入和显影导出，真实原始素材归档。
- 跨端 `.argentroom` 工程、材质/冲印路线与支持范围内的编辑参数；并非全部 Android 功能、所有 RAW 压缩或镜头接口已经完全等价。
- 相机模式、平台图像 API、24MP RAW 安全上限、内存和硬件调度仍有实际设备限制。相机真 RAW、50MP、GPU/NPU、实机速度和 Huawei NEXT 兼容性不作保证。

## 验证和源码

- 实际生产运行：[GitHub Actions 52229433422](https://github.com/zy839971925-zyy/Argentroom/actions/runs/52229433422)，Apple 与 OpenHarmony 均成功，明确复用相同完成的 CI 产物，未重复构建。
- Apple 实际 iPad 模拟器两项 RAW 深裁 / 原生帧所有权测试通过；真实 ARM64 device archive 成功。OpenHarmony 实际公共 SDK 编译与 ARM64 ELF 校验成功。均不等于实体设备安装通过。
- 两包全部 159 光谱资源、139 个封面资源及原有许可资源逐字匹配冻结源码；项目源资源、LibRaw、附带许可与真实 SHA 均有记录。
- 对应源码：[8dc0ab89](https://github.com/zy839971925-zyy/Argentroom/tree/8dc0ab89e8bba8a867f19f80aa2cbc4e4be0662f)，tag 指向此提交。编译入口：`platform/apple`、`platform/harmony` 和 `platform/common`。完整 GPL-3.0-only 源码含 LibRaw 使用者源码与构建脚本，LibRaw 0.22.2 对应源及 LGPL-2.1-only 分发材料见附带 ZIP。

### 合法设备验证

- Apple：[注册设备与 Xcode 分发](https://developer.apple.com/documentation/xcode/distributing-apps-to-your-development-devices)、[Ad Hoc 配置描述文件](https://developer.apple.com/help/account/provisioning-profiles/create-an-ad-hoc-provisioning-profile/)。请通过自己的合法 Apple 签名与设备配置信息进行重签或重新构建；不包含开发者密钥、签名或描述文件。
- Huawei：[调试证书](https://developer.huawei.com/consumer/cn/doc/app/agc-help-add-debugcert-0000001914263178/)、[项目调试 Profile](https://developer.huawei.com/consumer/cn/doc/app/agc-help-add-debugprofile-0000001914423102/)、[指定设备发布说明](https://developer.huawei.com/consumer/cn/doc/harmonyos-faqs/appgallery-kit-faq-0032)。还需匹配官方 HarmonyOS SDK、对应包名、证书、设备配置和真实设备验证；本 Beta 仅提供已经证实的 OpenHarmony 公共 SDK 构建。

**SHA-256（原始未签包）：**

```
1e1fa1f5331b7f61b1eb5bfc3fab7532ea25029e229d4d0cb9c2058a61a0fd4b  Argentroom-Apple-native-v1.4.8-beta.1-UNSIGNED.ipa
042872baeb5fc51fb9e0bc2197cc412140c8d85a7915222c094f74a141bb5c5c  Argentroom-OpenHarmony-API26-native-v1.4.8-beta.1-UNSIGNED.hap
```

自行重签后的 SHA 会改变，不能用上面的原始包 SHA 判断自己的已签副本。请保留原始照片、独立工程和兼容版本，Beta 不保证直接覆盖其他账号/签名构建。
