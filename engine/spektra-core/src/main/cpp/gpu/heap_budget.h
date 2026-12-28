// SPDX-License-Identifier: GPL-3.0-only
#ifndef SPK_GPU_HEAP_BUDGET_H
#define SPK_GPU_HEAP_BUDGET_H
#include <cstdint>
namespace spk::gpu {
// The driver's estimate includes current allocations. Using max(estimated
// usage, our exact charged allocations) is a lower bound, not their sum:
// HOST_VISIBLE and DEVICE_LOCAL may refer to precisely the same heap.
// A missing/invalid estimate cannot tighten the established safety policy.
enum class HeapBudgetDecision { unavailable, allow, deny };
constexpr HeapBudgetDecision driver_heap_budget_decision(uint64_t heapSize,
    uint64_t reportedBudget, uint64_t reportedUsage, uint64_t ownBytes,
    uint64_t request) {
    if (!reportedBudget || reportedBudget > heapSize) return HeapBudgetDecision::unavailable;
    const uint64_t usage = reportedUsage > ownBytes ? reportedUsage : ownBytes;
    return usage <= reportedBudget && request <= reportedBudget - usage
        ? HeapBudgetDecision::allow : HeapBudgetDecision::deny;
}
}
#endif
