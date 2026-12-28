# Vulkan driver heap budget: distinct from the process memory coordinator

Independent research candidate based on the minimum workgroup compatibility change, not a release. This change does not alter film color, shader math, precision, clamp, or grain. It does not add new GPU requirements, permissions, vendor heuristics, or NPU workloads.

## Why the current static test is insufficient

The existing process memory coordinator tracks actual successful buffer memory requirements and already allows scoped idle kernel reclaim. The Vulkan host only checked the physical heap's static total size; competing system activity can reduce its current usable allocation budget. Host-visible and device-local memory types can both select the same physical heap. Adding typical host/device expected sizes or driver's usage to the process totals would double-count on such systems.

Official Vulkan [memory-budget extension](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_memory_budget.html) and [budget properties](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryBudgetPropertiesEXT.html) define the values as estimates, not guaranteed availability. [Initialization / physical-device-level functionality](https://docs.vulkan.org/spec/latest/chapters/initialization.html#initialization-extensions-physical-device) permits querying an advertised device extension with API 1.1 on both sides before creating the logical device. The new entry point is dynamically looked up; no static Android loader symbol dependency or logical-device creation change. If the extension, API, function pointer or valid heap data is absent, existing allocation policy still applies. No device-model guess.

## Allocation contract

- Only **new actual Vulkan buffer allocations** consult the exact selected memory type's heap and actual `VkMemoryRequirements.size`. Reusing a warm valid buffer introduces no query or new charge.
- Track each completed allocation, bound and mapped when required, on exactly one actual heap. On release/trim/cancellation fallback the allocation and the corresponding process reservation are released together. Failed temporary allocations never become persistent charges. The one tiny direct probe allocation is transient, under the same serialized context, not persistent budgeted storage.
- Estimated external usage and this engine's exact live allocation count overlap. Use the greater as a lower bound, not their sum. Admission against the process coordinator is independent and retained. The driver still has the final allocation result; it can return an allocation error even after a valid estimate allows it. Infrastructure telemetry can lag and is not an OOM-proof mechanism.
- If insufficient headroom is reported for a new allocation, existing scoped reclaim may release only other idle kernel groups, once, under the existing mutex. Never reclaim an open resident frame. If still insufficient, use the unchanged bounded halation band reduction or CPU fallback. Do not change an optical threshold or represent refused output as success.
- Actual supported heap usage / budget / our allocation are appended to the backend diagnostic string; no individual photo information is involved. Test limit can only lower capability and exists only in an expressly compiled host test backend, never Android.

## Real evidence

Actual local Mesa llvmpipe, LLVM 19.1.7, physical API 1.4; one actual physical heap, memory type flags `0xf`, therefore a unified host/device heap. Real `VK_EXT_memory_budget` advertised. A bounded 32 MiB allocation initially did not raise reported usage; committing the mapped memory raised reported usage (e.g. 1,410,695,168 → 1,448,054,784 bytes). Its free was not immediately reflected. This directly illustrates advisory estimates and why accounting must not simply use a driver estimate as actual allocation size. Query worked without enabling the extension on the logical device and with actual Khronos validation loaded. No system OOM deliberately induced.

Shipping production object (`-O3 -ffast-math -fno-finite-math-only`, same common engine objects), no host override symbols or static `vkGetPhysicalDeviceMemoryProperties2` symbol, real Vulkan and real optical pipeline: 24 complete outputs 32,345,280 B identical to the fixed previous branch when run under the same `LP_NUM_THREADS=4` / Khronos synchronization validation settings. Candidate repeated outputs identical too. The first comparison against an earlier different Mesa configuration found 433 differing FP32 values in three film frames, max 2.8871e−7; executing the *unchanged old backend* under the new environment reproduced all those differences exactly. Same-environment direct old/new comparison zero differences, all original evidence retained locally. This is not a claim that cross-driver GPU FP32 is bit-exact to the CPU.

Real driver-budget host test (the extension and real driver are still required; a host-only cap lowers the effective allowance):

| Actual test | Exact GPU allocation | Driver admission / result |
|---|---:|---|
| Whole scatter 193×137 | 1,696,428 B | 6 queries, zero denials |
| Warm reuse under one-byte cap | 1,696,428 B | no new query, exact previous output |
| New request under one-byte cap | 0 | real request refused, host sentinel untouched |
| Under 1 MiB cap | 535,560 B | 8 actual GPU bands / 136 dispatches, exact whole result |
| Simulated unavailable-query route | 1,696,428 B | no new budget query, exact original output |
| Idle scan occupying same heap | 636,528 B | real old scan buffers held |
| Subsequent constrained halation | 1,696,428 B | actual driver denial reclaimed idle scan, whole output exact; next scan rebuilt exact |
| Active resident source | 951,876 B | denied new pass did not evict or change resident plane; exact f32 source read back |

The actual host test completed 81 admission queries / 12 constrained denials and all assertions. At every observed step, the exact per-heap tracked sum equalled GPU bytes of the process coordinator; after every release and normal idle trim, both were zero. Khronos synchronization validation requested, actual layer loaded, no VUID / hazard errors. No runtime allocation cap in the production object.

The no-secret dedicated workflow compares the exact parent again, uses actual Mesa, executes the constrained test, and executes all unchanged Shipping GPU gates with the production object's same shared Engine objects. Evidence from those gates is not claimed until the actual run completes. No iOS/Metal change. No Redmi, Snapdragon, Dimensity, Xring or Mali device-energy/performance claim. A small software GPU does not predict phone latency or physical accuracy. Actual device budgets, thermal load, driver fallbacks and time-to-save must still be measured on the supported phones.
