// SPDX-License-Identifier: GPL-3.0-only
#ifndef SPK_GPU_HALATION_WORKGROUP_H
#define SPK_GPU_HALATION_WORKGROUP_H
#include <cstdint>
namespace spk::gpu {
constexpr uint32_t kHalationWorkgroupX=32;
constexpr uint32_t kHalationTileSharedBytes=3u*32u*32u*sizeof(float);
// Vulkan Core guarantees 128 compute invocations, not 256. Both variants
// use the same complete 32x32x3 transpose tile and the same arithmetic. Only
// lane ownership, per-pixel dispatch height, and line-thread count differ.
constexpr uint32_t halation_workgroup_y(uint32_t invocations,uint32_t x,uint32_t y,uint32_t z,uint32_t shared){
    if(x<32||z<1||shared<kHalationTileSharedBytes)return 0;
    if(invocations>=256&&y>=8)return 8;
    if(invocations>=128&&y>=4)return 4;
    return 0;
}
}
#endif
