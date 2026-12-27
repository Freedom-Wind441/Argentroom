# Argentroom 1.4.6 · 工作室交接

基于 main 的 `b7be4cfe80a094bae3b2d9e9f9dfeba8e790c3b6`，版本 1.4.6（45）。仅提交到 `product/studio-refinement-1.4.6`。应用 ID、正式签名配置和发布工作流保持原样。未制作发布包。上次的边界记录见 [1.4.5](PRODUCT_145_CAMERA_HANDOFF.md)。

## 从编辑到出片

1. 旧导出面板按输出格式、场景线性及物理片边状态有条件地挂载边框折叠区。没有发现按机型或渲染模式直接显示该项的分支。以前简单模式还把片边重定向到了胶片。
2. 手机、宽屏和简单/专业工作区共用片边入口。胶片片边作用于渲染，相纸与画框作用于输出。物理片边优先，关闭后恢复相纸选择。沿用原来的全局继承、拍摄参数和逐张覆盖逻辑。切换工作区不改底片或重置配方。单张导出不再挂载边框编辑器，批量输出在高级设置中保留相纸能力。高位深及场景线性沿用原有格式限制。
3. 保留三项胶囊与独立相机。图库合并常用筛选，按需展开搜索，返回先收搜索。相册将创建动作移到标题区。设置快捷定位按实际排版测量。引导页切页回到页首。编辑面板分别记住简单和专业的高度，仍保留拖动、收起和原有最小高度。只有相机进入沉浸模式。

## 界面和运动

[React Bits](https://reactbits.dev/)、[Aceternity UI](https://ui.aceternity.com/)、[Motion Primitives](https://motion-primitives.com/docs/animated-background)、[Cult UI](https://www.cult-ui.com/docs/components/toolbar-expandable)、[Animate UI](https://animate-ui.com/) 与 [Libraries.dev](https://libraries.dev/) 用作交互参考。只提取共享选中底、短行程按压、按需展开和内容交接。原生 Compose 实现，不引入网页依赖。[Apple HIG](https://developer.apple.com/design/human-interface-guidelines/motion) 的减弱动态效果原则用于即时落位。SpDesign 管理尺寸、字号和圆角，SpMotion 管理回弹、切页和淡入淡出。触感跟随离散选择和刻度，连续拖动期间避免重复触发。保留键盘、无障碍选中语义、系统动画关闭和低内存材质回退。

相机参考 [X2D 控制屏](https://cdn.hasselblad.com/manuals/X2D-100C-User-Manual/User_Manual/X2D_100C_User_Manual_v1_EN.pdf#page=34) 和 [Leica LUX](https://leica-camera.com/en-US/photography/leica-apps/leica-lux) 的焦段直达与参数分层。固定镜头和自动镜头共用切换处理，清除上一镜头待恢复的曝光与变焦。独立展示相机 EV 和胶片 EV。快门反馈之后，状态线跟随曝光、原片入账和显影任务。只有当前任务提供进度时才显示其进度，排队不代表已写入相册。

## 相机与色彩的证据边界

| 环节 | 本次处理及可验证边界 |
|---|---|
| Camera2 最高分辨率 | 对 API 31+ 的独立 maximum map 同时读普通与慢速 RAW_SENSOR 尺寸。记录最大模式像素阵列、有效区、畸变校正前区域、最短帧间隔、停顿、组合数量、像素模式请求键和 RAW 能力。普通 CameraX 拍摄流尺寸另列。没有打开独立最大像素模式。|
| 2× 视场 | 请求与确认倍率都须为有限正数。固定视场时沿用全尺寸 RAW 解码后的线性中心裁切。逻辑多摄切换、倍率未确认或实际 DNG 尺寸及焦距冲突时保留同快门 JPEG 路径。8193 × 6145 在 2× 下按轴向下取整得到 4096 × 3072，方幅为 3072²。JPEG 已由相机取景，不再除以倍率。最终尺寸仍经 cameraPrintDimensions 限制，不插值扩图。|
| 源文件 | 保留原有拍摄日志、私有原片、恢复与同快门回退。裁切只写入显影配方。没有重写原始 DNG，也没有把嵌入预览提升为导出源。进程被杀和相册拒绝写入仍需在真机校验私有原片哈希及重新入库。|
| 外部 RAW | 继续使用仓库锁定的 [LibRaw](https://www.libraw.org/) 0.22.2。后缀无法保证机身和压缩变体可解码。保留预览与完整解码分离。后续用同一色卡的 Bayer、X-Trans、压缩 DNG、CR3、NEF 和 ARW 分别核对黑电平、白平衡、有效区和方向。|
| JPEG / HEIF | 参照 [darktable 输入配置](https://docs.darktable.org/usermanual/development/en/module-reference/processing-modules/input-color-profile/) 和 [Android ImageDecoder](https://developer.android.com/reference/android/graphics/ImageDecoder)。沿用解码位图的色彩空间、传递函数、宽色域到线性 ProPhoto 的转换和支持设备的增益图路径。已做局部调色的照片无法唯一还原场景光。没有做全局色相补偿。尚需实机对比相同色块的 sRGB、P3、HEIF、带增益图与无配置文件样本。|

[CameraCharacteristics](https://developer.android.com/reference/android/hardware/camera2/CameraCharacteristics#SCALER_STREAM_CONFIGURATION_MAP_MAXIMUM_RESOLUTION) 的尺寸表无法证明特定组合能出片。真机下一步先按公开 ID 或 logical parent 固定物理输出，用独占会话验证 [输出模式](https://developer.android.com/reference/android/hardware/camera2/params/OutputConfiguration#addSensorPixelModeUsed(int)) 和请求键。将 RAW Image 的时间戳与对应物理结果匹配后才可交给 DngCreator。缺少同帧 JPEG 时不得拼接第二次快门。写盘同步并复读校验后交给既有日志，超时关闭所有 Image 并恢复普通会话。记录 [RAW 裁切区](https://developer.android.com/reference/android/hardware/camera2/CaptureResult#SCALER_RAW_CROP_REGION) 的适用条件。普通 RAW 不保证返回这个键。用带角点标记的图分别拍 1×、2×、物理长焦及横竖方幅，比对预览、JPEG 与 DNG 的四角和中心。仅凭尺寸或缺失的焦距信息仍不能确认视场。没有提前裁 Bayer 或修改自动测光域。

## 性能与 800T

对照 [Spektrafilm glare.py](https://github.com/andreavolpato/spektrafilm/blob/3bb2c2d2801ff68b92019cf1dbcbb133d60832bc/src/spektrafilm/model/glare.py) 和 [filming.py](https://github.com/andreavolpato/spektrafilm/blob/3bb2c2d2801ff68b92019cf1dbcbb133d60832bc/src/spektrafilm/runtime/stages/filming.py)。扫描眩光与胶片光晕分开处理。保留随机场、Gaussian、归一化的顺序，不动种子、采样、800T 光晕、光谱表和精确路线。

快速扫描去掉写满前清零及一次整面复制。小半径 FIR 保留独立输出，完成后交换所有权。仅单个粗层核在下采样完毕后复用原平面，原尺寸层此时只逐点读取自身。4096 × 3072 的 float 平面为 48 MiB，大半径少一个此尺寸的临时分配。此数值是分配量差，不能当进程峰值。高通和联发科共用该路径，保留已有分带、线程和降级选择。未按品牌硬编码并发或降低分辨率。

运行 `bash tools/perf_lab/compare_fast_plane.sh` 需要本地有基线提交。Linux x86_64，g++ -O2，SPK_NUM_THREADS=4，交替先后顺序，预热一轮、取 11 轮中位数。70 对输出逐字节相同。共享主机同时存在其他任务，只能作为局部观察。

| 4096 × 3072 单通道 Gaussian | 基线 | 候选 |
|---|---:|---:|
| σ 0.90 | 163.301 ms | 145.143 ms |
| σ 8.00 | 240.537 ms | 130.416 ms |

这些数据没有覆盖整张照片导出时间、真机功耗、热降频或 GPU。没有高通或联发科实机数据。

## 实际验证

- [八组界面对照与复现方法](PRODUCT_146_COMPARISON.md)。1.4.5 基线在独立工作树加入同一宿主测试，原产品源码不变。
- Linux 主机编译并运行 `test_edge_fast`、`test_fast_route`，两者通过。g++ 非指定参考工具链，后者跳过了精确路线的 golden digest。800T 无颗粒的快速与精确路线比较，ΔE2000 平均 0.0043、p99 0.0126。此值不能评价真实底片还原准确度。
- NDK r28c 的 aarch64-linux-android24-clang++ 成功编译 `fast_blur.cpp` 和 `scanning.cpp` 两个改动单元。未运行设备端原生测试、签名或发布任务。
- 基线的长时间分带扫描 test_band_seam_sweep 按收尾要求提前停止，未计为通过。
- 首次候选编译时绑定流尺寸文案晚于资源生成，报缺少 studio_bound_size。重新生成资源后 Debug Kotlin、测试 Kotlin、8 个测试类共 38 项通过，0 失败，0 跳过。编辑器工作区 3、编辑控件 9、导出面板 7、边框 5、底栏策略 2、拍摄像素 4、相机会话 7、截图 1。未跑全量测试。

```sh
ARGENTROOM_STUDIO_PROOFS=1 ./gradlew -Pspk.abis=arm64-v8a :app:testDebugUnitTest \
  --tests '*StudioComparisonTest' --tests '*FrameStyleProofTest' --tests '*ExportSheetUiTest' \
  --tests '*EditorWorkspaceTest' --tests '*SpEditorChromeUiTest' --tests '*CameraCaptureQualityTest' \
  --tests '*SpCameraSessionPolicyTest' --tests '*FrostDockPolicyTest'
```

实际使用与仓库版本匹配的本地 Gradle 9.6.1、JDK 21，单次 Gradle 进程内执行 Kotlin 编译。上面给出用仓库 wrapper 复现的命令。
