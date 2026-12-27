# Skin accelerator research and real device probe (1.4.7)
The shipping model and CPU backend remain unchanged. The physical film pipeline
is a spectral numerical model, not a neural network: LUT interpolation, density
curves, spatial filters, halation and printing. Keep existing deterministic
native CPU/SIMD and Vulkan feature gates; do not route these arbitrary kernels
to an NPU or lower precision just because a chip has one.

Only the optional skin finder is an appropriate NPU candidate. The pinned
Google Selfie Multiclass float32 model contains 175 operations: 67 Conv2D,
18 DepthwiseConv2D, 25 Add, 18 Mul, 20 Reshape, 8 Transpose, 6 Softmax, 6 Sum,
3 ResizeBilinear, 3 ResizeNearestNeighbor and 1 TransposeConv; FP32 RGB
256×256×3 input, FP32 six-class 256×256 output. No model weight or default
inference change is included here.

## Evidence on the actual model
LiteRT 2.3.0 host CompiledModel on x86-64 (9 schedulable CPU cores, three
synthetic image inputs, 12 interleaved warm trials per configuration).
These are machine-specific wall time and whole-process CPU time, not energy
or a physical phone export benchmark. All configurations gave exactly equal
logits, zero skin probability MAE and 100% argmax agreement.

| CPU threads | warm p50 ms | p90 ms | process CPU p50 ms |
|---|---:|---:|---:|
| runtime default |80.71|84.55|80.71|
| 1 |79.55|81.65|79.45|
| 2 |45.26|48.27|87.91|
| 4 |31.40|31.81|113.65|
| 6 |25.48|27.89|133.62|
| 8 |22.89|25.92|137.49|

Two threads is a promising latency/CPU-work compromise on THIS host; more
threads traded additional CPU work for latency. Do not translate these numbers
to battery joules or Snapdragon/Dimensity. Run the actual device probe before
changing an Android default. The existing native renderer now respects
sched_getaffinity and its background export scheduling reservation, so do not
blindly force every core on every frame.

Reproduce using Python ai-edge-litert==2.3.0, numpy, ml_dtypes:

    python3 tools/perf_lab/skin_backend_probe.py app/src/main/assets/models/selfie_multiclass_256x256.tflite --out /tmp/skin-backends.json

Strict GPU and NPU-only host creation actually failed on this host. Vendor
compiler probes from the pinned runtime plugin found exact SoC names
(mt6989, mt6991, mt6993), but failed on the absent NeuronAdapter for MediaTek
(including static whitelist diagnostic). Qualcomm SM8750 and SM8850 failed
because libQnnHtp.so, libQnnSystem.so and matching QAIRT libraries were absent.
No model compiled for these NPUs, no actual NPU inference, no device speed
claim. Vendor toolkit may have distinct licensing from the open-source wrapper.
Do not package all proprietary libraries or fetch unofficial binaries.

## Real phone qualification
The test-only platform Instrumentation adds an explicit mode:

    adb shell am instrument -w -e skin_backend_probe true com.argentroom.app.test/com.argentroom.app.ReleaseCandidateSmokeInstrumentation

Use the exact installed matching minified test candidate and instrumentation
APK. This measures actual pinned CPU and, only if runtime reports a registered
NPU, strictly attempts NPU+NONE (2.3.0's NPU-only convenience API normally adds
CPU silently). This diagnostic uses the direct asset API; it deliberately
does not change the shipping file-backed extraction or backend. It verifies
the model SHA, records setup/first invocation, twelve warm samples, device
and SoC, thermal status, process CPU time, PSS, logits and derived skin
probability agreement. It is NOT a replacement for release validation.
No vendor NPU is shipped in the generic package. Even strict compile/run is
not definitive placement proof: native
`LiteRtCompiledModelIsNonCpuFullyAccelerated` or operator-level profiling
must corroborate before labeling NPU acceleration. On real Redmi K80 Ultra
and Qualcomm phones, measure same-original masks against CPU, 20+ repeated
interleaved trials with thermal state and real energy/rail data where
available. Run human diverse portraits, no-person images, edge and low-light
cases; evaluate probability/IoU and final edit output, not just top class.
Keep CPU fallback and fail closed if quality, latency, energy or package cost
is worse.

Storage: the model is bundled offline, extracted only upon first use; default
float32 bytes are pinned. APK AssetManager implementation is not guaranteed
zero-copy (actual 2.3.0 JNI imports AAsset_read), so eliminating the extracted
copy without measuring retained model memory might trade disk for RAM. A
lossless block-shuffle/deflate experiment reduced model storage from
16,371,837 B to 13,923,412 B (2.45 MB); genuine original output SHA identical,
Python decode ~47 ms median. This remains a research candidate until bounded
mobile extraction/cold-start comparisons demonstrate no material regression.
No hidden FP16 substitution.

Sources: [LiteRT 2.3.0 release](https://developers.google.com/edge/litert/releases/litert_oct),
[pinned Kotlin Model API](https://github.com/google-ai-edge/LiteRT/blob/v2.3.0/litert/kotlin/src/main/kotlin/com/google/ai/edge/litert/Model.kt),
[Qualcomm LiteRT](https://developers.google.com/edge/litert/next/qualcomm),
[MediaTek LiteRT](https://developers.google.com/edge/litert/next/mediatek),
[NPU acceleration](https://developers.google.com/edge/litert/next/npu),
[Android NNAPI deprecation](https://developer.android.com/ndk/guides/neuralnetworks/).
