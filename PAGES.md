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

## 研究页与完整材料档案

- `algorithm.html`：从实际源码解释输入、光谱感光、显影、空间作用、印放和扫描，互动图表标注原配置数据与概念演示。快速、精确与 Vulkan 是不同维度。
- `films.html`：拍摄胶片（125）、印材（13）分列；Film Lab 12 材料中包含八个拍摄模型与四个印放模型。八份显影变体不重复计入材料总数。LC Standard 作为实际独立配方展示，不虚构乳剂。
- `science/`：原版配置文件及其版权声明完整复制自 `science/snapshot.json` 指定的发布提交，浏览器按需读取单卷文件。原始数据保留缺失值和全部数值精度。曲线 JSON 的 SHA-256 已逐项与应用的校验索引核对。保留模型自身数据许可与变更记录，未重新授权。
- 将来正式版模型或资料升级：在干净并审核过的应用版本 checkout 中执行 `python refresh-science.py /path/to/Argentroom`；按新登记表检查数字、Leica 配方、来源说明与旧版手册基线是否仍准确，复核页面后提交 gh-pages。App 下载继续独立跟随最新正式发布。
