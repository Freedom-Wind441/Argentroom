# Argentroom · Stable / Beta 渠道发布规范

状态：独立开发分支第一版。正式 v1.4.6 不改动。本分支不触发正式签名、不创建任何 Release。此文描述下一次真实发版时使用的流程；只读合同检查器已写好，发布工作流尚未改造或实际运行。

## 用户体验

| 渠道 | 来源 | 默认 |
|---|---|---|
| Stable 正式 | 官方 GitHub API `/releases/latest`，保持正式版原有回退路线 | 是 |
| Beta | 同一仓库 `/releases?per_page=20`，固定请求，1 MiB 响应上限；最高合法数字版本且有唯一规范 APK 的正式版或预发布 | 主动启用 |
| Nightly | 暂不上线。频繁变动会扩大质量、分发和签名成本；之后按需可设第三渠道 | 否 |

2026-12-27 实际公开列表：18 条，163,815 B，最新正式版 v1.4.6；历史 v1.3.10、v1.3.11 为预发布。Beta API 失败或没有可选项时回退 Stable（明确标识），不是用第三方镜像或 Atom 猜测 Beta。最近 20 项依赖下面的新发版单调递增合同，不是无限历史扫描。安装前始终核验真实 manifest 中的 versionCode、versionName、applicationId、原证书、ARM64 ELF 和文件长度/摘要。

## 版本与标签：两渠道共用一序列

1. 保留 `com.argentroom.app` 和原正式签名。版本名始终是规范数字 `MAJOR.MINOR.PATCH`，Git tag 为 `vMAJOR.MINOR.PATCH`，资产名称为 `Argentroom-vMAJOR.MINOR.PATCH.apk`。Beta 通过 GitHub `prerelease=true` 表示，不在包名、versionName、tag 或版本号上另造后缀。
2. 首个未来候选可用 `v1.4.7` / 46（先检查真实最新已签名候选，不能照抄历史数值）。无论渠道，**每次重新构建有不同内容的公开包都同时推进 versionName 和 versionCode**。正式版已到 45；Beta 也要占用全局版本序号，不得给正式版复用低于已公开 Beta 的序号。
3. 测试版确认可转正时：完全相同的 APK、同一 tag、同一版本号、同一 SHA-256；只将 GitHub Release 设为非预发布且 latest。不会再次下载给同版本 Beta 用户，不需要重新签名或构建。若变更代码、资源、签名或 APK 任一字节，必须新版本、重新审计和签名。
4. 若 Beta v1.4.8 高于当前 Stable v1.4.7，选择 Stable 仍保持已安装版本，等待真正可覆盖的 Stable，不做降级。旧版 Stable 用户可继续接收高于自己版本的下一次 Stable。
5. 发布过的 tag、资产和支持文件不可替换/删除来重新用版本号。建议在未来明确获准后启用 GitHub immutable releases，避免人手误操作（仍允许编辑预发布状态；[官方说明](https://docs.github.com/en/code-security/concepts/supply-chain-security/immutable-releases)）。

## 下一次签名工作流

沿用已实际运行成功的 v1.4.6 ARM64 单次构建/签名三 Job 流程（build→sign→publish）。不要为 Beta 再造低权限或非正式签名路线。

- 从确认过的 main 提交生成版本、校验 reviewed tree、检查所有已公开/保留候选的最大数字 tag 与 APK versionCode；使用 `channel_contract.upgrade` 进行严格排序校验。检查当前 main/head、同样 tag 未占用和原证书一致。不能通过最近 stable 的 versionCode 推断当前最大 Beta code。
- 保留构建和签名单独的 Job；下载仅基于不可变 Artifact ID、SHA-256 和来源 run/head；保护 `release-signing` 环境与原签名；一次 ARM64 build、一次签名、16 KiB zipalign + ELF、APK manifest 和签名检查（不放弃这些验证）。Release 仅 APK，支持文件与 SPDX 回到 release-support 的固定提交。
- 在原发布步骤创建 draft 时为 Beta 指定 `--prerelease`，校验 draft + pre-release 标志、唯一 APK 的 SHA、文件长度和来源 tag 后编辑为公开、`--latest=false`。Stable 直接发布走原来的 `--latest`，但同样要检查全局版本号递增。
- Beta→Stable 的转正路径不进入 build/sign 阶段。使用保护环境、与原工作流相同的发布并发组 `argentroom-release`，默认只读权限；仅显式获准的转正步骤持有 `contents:write`。转正依赖维护者确认审查范围，不能把“Beta 已上传”当作质量自动合格。
- Pages 下载入口应继续使用官方 `/releases/latest`（Stable），另设明显的 Beta 跳转链接；不要将 Beta 标为 Stable。无须修改已经发布的 v1.4.6。

## 转正验证（不需要重建/重签）

`tools/release/channel_contract.py` 是只读、可测试的元数据和字节合同，不是独立签名工具。下一次工作流可按以下顺序接入：

1. 传入**明确审核过的**候选 tag、提交 SHA、APK SHA-256 和 release-support 提交。通过官方 API 取候选 release、目前 Stable latest；要求候选为公开预发布，tag 唯一且绑定已审查源码。所有 APK 只能由固定 GitHub 规范资产 URL 下载；按大小/摘要校验。下载已有 Stable APK。
2. 分别用 `apksigner verify --verbose --print-certs`、`zipalign -c -P 16 4`，及两个 tag 的真实源码下各自 `tools/release/check_candidate.py --certificate ... --tag ... --apk ... --aapt ... --update-channel github` 校验正式 signer 和包/ABI/公开许可。实际 `aapt2 dump badging` 获取两版 versionCode，不靠元数据标题猜测。
3. 用固定 release-support commit 读取候选 SHA256SUMS（另检查许可证/对应源码路径）。执行：
   ```sh
   python3 tools/release/channel_contract.py \
      --beta-json beta.json --stable-json previous-stable.json \
      --beta-code "$BETA_CODE" --stable-code "$STABLE_CODE" \
      --apk beta.apk --stable-apk previous.apk \
      --reviewed-digest "$REVIEWED_SHA256" --support-manifest pinned-SHA256SUMS.txt
   ```
4. 只有上述全部通过且用户明确允许转正，同时复查最新 Stable、候选 release ID/tag、资产 ID、SHA、tag commit 均未变化，才在保护的 publish Job 按固定 release ID 调用官方 GitHub API PATCH，设置 `prerelease=false, make_latest="true"`。绝不上传文件或修改 tag、不动 APK、没有签名密钥参与此操作。若该动作的响应不确定，先 GET 当前状态，不盲目重试。
5. 重新读取候选 release 及 `/releases/latest`，再次调用只读合同检查器，额外传入初始快照和 `--after-json after.json --latest-json latest.json`；检查原 ID、asset ID、长度、SHA 均未变，并重新下载对比同一审核 APK 与 tag。若最新 Stable 已推进或任何校验不一致，停止并报告。不要覆盖现有正式发布。

发布端运行说明仍待实际有 Beta 候选时验证。GitHub API 及预发布语义：[发布 REST API](https://docs.github.com/en/rest/releases/releases)、[管理 Releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository)。

## 工程验证边界

- 当前开发机不是 Android 真机。用锁定 Kotlin 2.4.21 / coroutines 1.9.0 / JUnit 4.13.2 / org.json 20231013 直接编译真实 AppUpdater / UpdateController / downloader / verifier 与四组测试（仅 Android 外部接口替身）：48 项通过。
- Python release channel 合同 3 项通过；不会向 GitHub 写入任何内容。
- 另新增 Robolectric 偏好迁移及 Compose 渠道选择测试，尚待 Android Gradle 环境实际运行。不能据此宣称 APK 已编译、实际覆盖安装或真实网络下载成功。
- 默认 ARM64 修改五个 Android 模块；CI x86_64 测试必须保留显式 `-Pspk.abis=x86_64`。现有正式 APK 已经只有 ARM64，故这一步节约的是缺省开发构建工作，不会再次显著缩小正式包。
