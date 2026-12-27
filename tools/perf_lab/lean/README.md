# ARM64 轻量化可逆实验 / reversible lean-asset prototypes

Pinned baseline: `v1.4.6` main `e676cb017f88639a4e84a575ba26bddfecd799b3`. This branch is separate from the opt-in Stable/Beta candidate. No model replacement/quantization, network model download, changes to public APK, existing source asset, version, signer, or production C++ loading route. Do not package both representations in a final APK.

## 实测体积

v1.4.6 ARM64 APK = 47,774,783 B; SHA-256 `15670a4b11e4717548cb5a0001ab55c586c2db4169fda44666e250eabf7e1f92`. 11 native libraries all ARM64; zip/ELF alignment 16 KiB. v1.4.5 = 47,758,399 B. Default-only ARM64 Gradle filters already changed in separate opt-in channel work; current formal APK has no other ABI.

| 部分 | 当前 APK 成本 | 无损新容器 | 差额 |
|---|---:|---:|---:|
| 原生 FP32 人体/皮肤分割模型 | 16,371,837 B | 13,923,412 B | 2,448,425 B |
| 光谱 LUT (原 NPY 5,972,096 B) | 4,771,511 B | 1,822,765 B | 2,948,746 B |
| 合计 | 21,143,348 B | 15,746,177 B | **5,397,171 B** |

Projection only: both replacements with no duplicate original assets would reach approximately 42,377,612 B (11.3% reduction, before decoder/ZIP alignment/other changes). There is no built Android compact APK. Compressed transport, installed APK, extracted model size and resident memory are different measurements.

## Reproduce original-byte checks

Requirements: Python3 (standard library), C++17/g++ and zlib, Kotlin 2.4.21 JVM compiler/JDK from the repository's versions. Work in an empty temporary scratch folder and use the existing original assets; no fetch or sign.

```sh
R="$PWD"
W="$(mktemp -d)"
T="$R/tools/perf_lab/lean"
C="$R/engine/spektra-core/src/main/cpp"
L="$R/engine/spektra-core/src/main/assets/spektra/luts/spectral_upsampling/irradiance_xy_tc.npy"
M="$R/app/src/main/assets/models/selfie_multiclass_256x256.tflite"
python3 "$T/pack_lut.py" "$L" "$W/lut.spklut"
g++ -std=c++17 -O2 -Wall -Wextra -I "$C" "$T/unpack_lut.cpp" "$C/io/npy_lut.cpp" -lz -o "$W/unpack-o2"
"$W/unpack-o2" "$W/lut.spklut" "$L" "$W/restored-o2.npy"
g++ -std=c++17 -O3 -ffast-math -fno-finite-math-only -I "$C" "$T/unpack_lut.cpp" "$C/io/npy_lut.cpp" -lz -o "$W/unpack-shipping"
"$W/unpack-shipping" "$W/lut.spklut" "$L" "$W/restored-shipping.npy"
cmp "$L" "$W/restored-o2.npy"
cmp "$L" "$W/restored-shipping.npy"
sha256sum "$L" "$W/restored-o2.npy" "$W/restored-shipping.npy"

python3 "$T/pack_model.py" "$M" "$W/model.arml"
kotlinc "$T/UnpackModel.kt" -include-runtime -jvm-target 17 -d "$W/model-probe.jar"
java -jar "$W/model-probe.jar" "$W/model.arml" "$M" "$W/restored.tflite"
cmp "$M" "$W/restored.tflite"
sha256sum "$M" "$W/restored.tflite"
```

2026-12-27 host results, Linux x86_64:

- LUT format SPKLUT1: fixed 192×192×81 unsigned 16-bit half-float bit patterns; reversible Y→X→wavelength modulo differences, raw DEFLATE. Pack size 1,822,765 B; SHA-256 `bce2fced39267ada5c6b1f0ead276dbc3d28c35929b87f5bb66e72d163ade13d`. Both actual C++ loaders restored **5,972,096 exact bytes and 2,985,984 exact float64 bits** using the real `io/npy_lut.cpp` parser; original/decoded SHA-256 `52f90c724811f5fab80769f8548bf24d08a521eb09e65ab6e016893258d2a783`. Reject seven corrupted/truncated/appended fixtures; compressed padding bits that do not change output are not a content error. Median in-memory parse O2 14.67 ms vs unpack + parse 54.0 ms; Shipping 15.65 vs 46.02 ms, once per engine LUT load. The prototype restores the original NPY before the existing parser, so peak memory includes packed+decoded+double table; it does not optimize steady-state resident memory.
- Model ARML storage: exact FP32 bytes, including appended metadata; 256 KiB independent blocks, choose raw or 4-byte shuffle before DEFLATE. Pack 13,923,412 B SHA-256 `cb84b56ea77384e9779121892131b4e7afa2182f229517fa7bf6567bd550e4a1`. Actual Kotlin/JVM streaming decoder restored **16,371,837 bytes**, cmp and SHA-256 exactly `c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0` (the current SkinModelStore pin). Three reusable decode buffers <=832 KiB plus inflater; exact block sizes, output total, no trailing bytes, final actual SHA, rejected seven malformed fixtures plus cancellation. Median raw cached input copy+SHA to hash sink 18.1 ms, decode+SHA 66.7 ms. The measurements exclude Android filesystem write and LiteRT compilation/inference; no assumption of first-use speedup.
- Real runtime metadata cleanup in this isolated branch: `SharedFilmProfileMetadata` reads a bundled profile's three authoritative strings once across stock balance and HDR halation (instead of each caller re-parsing the large JSON independently). All 138 profile metadata values matched exactly (414 string checks); two actual JVM unit tests passed. In-memory already loaded JSON texts (not camera export): 7 warmed repetitions of the old two parses versus one parse across all 138 files gave medians 1,187.6 vs 593.8 ms. This removes redundant first metadata decode when both consumers access the same profile; it does not imply render time halves.

## Production integration gates (not yet applied)

1. Keep original source assets and authoritative SHA in Git for licensing/parity. Build-generated compact assets must replace original in APK, not duplicate it. Use AGP generated asset source with one explicit transform; verify actual merged APK inventory. Use existing signing, source support, APK identity and 16 KiB alignment. Source tree large does not equal APK large.
2. LUT decode needs actual Android asset open and bounded parser tests; existing C++ prototype uses zlib and fixed output CRC only as additional corruption detection (the SHA field is a pin, not a cryptographic verification). Runtime must preserve signed-APK provenance, run exact generator/decoder SHA gates, reject corrupt assets; prefer lazy decode, no persistent unpacked duplicate. Final Fast/Exact and same-input results must be byte-identical on Android, including 800T and special spectral observers/filters.
3. Independent resident-table experiment previously compared 138 default stocks and four stocks across six settings with the real C++ filming bake. Storing exact original FP16 values as FP32 (then promote at compute) saves 11,943,936 B of table residency, while Gaussian-smoothed tables, integration and all physics stay double; 17,915,904 output doubles matched bit-for-bit. Measured dispatch outside inner loop had essentially unchanged host bake medians. This is **not** a proof on device and not implementation in this branch. Fold LUT representation changes into a separate parity-reviewed patch, not a new Fast approximator.
4. Model: stream directly to the existing SkinModelStore .part file on first use with free-space and cancellation checks. Verify reconstructed original length/SHA before atomic rename. Reuse already-verified original file across upgrades. Keep offline operation and the same model/weights/license; Android first-use latency (decode, hash, write, model compile, first mask), memory and cancellation must be measured. A 48.6 ms host overhead is not a device claim. Never replace the bundled model or introduce model downloads silently. FP16 separate experimental candidate (prior host 8,287,665 B) needs independent labeled face/body masks, demographic/lighting coverage and Android parity; not part of this branch.
5. Device evidence (Qualcomm/Adreno + MediaTek/Mali): same-file JPEG/P3/UltraHDR/DNG, 4K/6K fast/exact, per-stage time, whole tap-to-save p50/p95, peak PSS, thermal/cancellation, energy if measured. No fake frame rate, watt/latency or device results. If cold-load overhead is materially worse, keep uncompressed model/LUT as default and prioritize cache allocation/resident improvement.
