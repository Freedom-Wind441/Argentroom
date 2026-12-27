# Standalone Apple Metal math candidate (not shipped)

This branch contains the 6.3 prototype handed off from commit
`a82a94c813d1c13ac7129046d58600dc666ad5f7` (GPL-3.0-only), reviewed against
the current engine's unchanged `gpu/vulkan_compute.h` and
`gpu/tests/pointwise_chain_oracle.h` rather than embedding duplicate headers.
It mirrors the pointwise filming, 81-band printing and scanner shaders.
The native product continues using the exact existing CPU engine.

The two deterministic synthetic 257-pixel cases compare FP32 against the
independent FP64 oracle with max absolute <=2e-5 and RMS <=5e-6; full vs
61-pixel blocks and repeated GPU output must be bit-identical. A second
case includes non-finite source components, negative values and a real
highlight range. This does **not** establish film-stock accuracy, device
energy use, full-engine parity or a speedup.

Host math (Linux or macOS, from this directory):
```sh
CORE=../../../../engine/spektra-core/src/main/cpp
c++ -std=c++17 -I"$CORE" -O2 -fno-fast-math -ffp-contract=off probe.cpp -o /tmp/argentroom-metal-cpu-probe
/tmp/argentroom-metal-cpu-probe
```

On an Apple machine with Xcode 16+:
```sh
xcrun -sdk macosx metal -c -fmetal-math-mode=safe -fmetal-math-fp32-functions=precise -ffp-contract=off Chain.metal -o /tmp/Chain.air
xcrun -sdk macosx metallib /tmp/Chain.air -o /tmp/Chain.metallib
xcrun clang++ -x objective-c++ -std=c++17 -I"$CORE" -fobjc-arc -O2 -fno-fast-math -ffp-contract=off -mmacosx-version-min=15.0 -DAPPLE_PROBE probe.cpp -framework Foundation -framework Metal -o /tmp/argentroom-metal-probe
/tmp/argentroom-metal-probe
ARGENTROOM_METAL_LIBRARY=/tmp/Chain.metallib /tmp/argentroom-metal-probe
```
If the macOS virtual machine exposes no MTLDevice, the test returns 77,
explicitly distinguishing successful compilation from missing GPU runtime
evidence. Actual hardware name/unified-memory capability is logged otherwise.
A real iPhone/iPad test and the production route eligibility boundaries
(grain, spatial halation/scatter, custom colour routes) are still required.
No credentials, app signing or release. References:
[MSL specification](https://developer.apple.com/metal/Metal-Shading-Language-Specification.pdf),
[precompiled shader library](https://developer.apple.com/documentation/metal/building-a-shader-library-by-precompiling-source-files),
[math mode](https://developer.apple.com/documentation/metal/mtlcompileoptions/mathmode).
