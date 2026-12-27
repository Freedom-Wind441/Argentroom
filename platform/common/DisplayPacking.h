/* Argentroom — final owned display-buffer compaction. GPL-3.0-or-later. */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>

namespace ar_display {
static_assert(sizeof(float)==4,"the final RGB ABI requires FP32");
inline uint8_t byte(float v) noexcept {
    if(!std::isfinite(v))return 0;
    return static_cast<uint8_t>(std::lround(std::clamp(v,0.f,1.f)*255.f));
}
// Only the uniquely owned writable *final* malloc allocation may be passed.
// The output 4-byte pixel prefix is strictly behind unread 12-byte RGB
// samples. Read ALL three components before writing even pixel zero. Access
// through unsigned char is permitted to alias object representations.
// Cancellation leaves a partially compacted allocation, which the caller
// must discard; it may never be published or reused as FP32.
inline bool compact(float* owned,size_t pixels,int(*cancel)(void*)=nullptr,void* user=nullptr) noexcept {
    if(!owned||!pixels||pixels>std::numeric_limits<size_t>::max()/(3*sizeof(float)))return false;
    auto* out=reinterpret_cast<unsigned char*>(owned);
    for(size_t i=0;i<pixels;++i){
        if((i&0x7fffu)==0&&cancel&&cancel(user))return false;
        const float r=owned[3*i],g=owned[3*i+1],b=owned[3*i+2];
        const uint8_t red=byte(r),green=byte(g),blue=byte(b);
        out[4*i]=red;out[4*i+1]=green;out[4*i+2]=blue;out[4*i+3]=255;
    }
    return !(cancel&&cancel(user));
}
// The engine's final RGB ABI is malloc/free-owned (including FrameOutput
// transfer and band frames), so realloc is legal. A failed shrink retains
// the original allocation and its valid RGBA prefix; never fail an already
// completed render merely because the allocator could not reduce capacity.
inline uint8_t* shrink(float* owned,size_t pixels) noexcept {
    void* p=std::realloc(owned,pixels*4);
    return static_cast<uint8_t*>(p?p:static_cast<void*>(owned));
}
}
