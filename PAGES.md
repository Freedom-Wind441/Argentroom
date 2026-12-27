# Argentroom 官网

此分支是 GitHub Pages 的静态网站。首页是 `index.html`；保留 `guide.html` 的章节链接及 `Argentroom-Guide-zh.pdf`。用任意静态 HTTP 服务打开即可，无部署依赖。

## 四张相机实拍

首页的「实拍手记」来自项目 README 已公开的同一组 REDMI K80 Ultra 内置相机样张。四张 `field/*.webp` 主图与应用源码的 `docs/images/camera-samples/` 对应文件逐字节相同；带 `-index` 的小图仅用于选择器。网页只做等比缩放，不添加滤镜、裁切或镜头参数。铁路展品和晴空立面保留原有片边。画面中的其他样片、界面记录和概念插图仍以各自的来源标识为准。

## 最新正式下载

- 首页所有下载入口的 HTML 默认指向本仓库 `releases/latest`，不写死版本、旧 APK 或中转地址。无脚本时也能从 GitHub 正式发布页下载。
- `release.js` 从 GitHub 官方 API 检查当前 latest：非草稿、非预发布，仓库、正式标签、资产名称和下载路径相符，只命中一个已上传的 APK 才启用直达下载。API 超时、受限或不认识的新命名规则时，仍打开官方 latest 页。
- 发布新正式版或撤回旧版不需要重新部署网站。对已打开的标签页，超过一分钟后会先恢复到稳定入口并在用户再次交互时刷新。网页不代替 Android 对包签名的验证。
- 技术手册标注其编写版本，不将旧版手册冒充最新版本的功能清单。

## 交互与视觉

用纸张、装片框、暗房试印与档案编号建立视觉顺序；全幅相机样片和既有逐项冲印对照不混为一类。键盘可在相片索引中用方向键、Home、End，放大后用左右键翻张、Esc 退出。关闭动态效果不会隐藏内容。

设计参考 Apple、Microsoft Surface、Anthropic 的产品叙事，以及 React Bits、Aceternity UI、Motion Primitives、Cult UI、Animate UI 和 Libraries.dev 展示的交互模式；不依赖这些站点的代码、脚本或 CDN。
