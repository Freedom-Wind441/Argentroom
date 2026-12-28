// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ARGENTROOM_HARMONY_RASTER_INGRESS_H
#define ARGENTROOM_HARMONY_RASTER_INGRESS_H
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <stdexcept>

namespace ar_harmony {
struct RgbaLayout {
    size_t row_bytes, source_stride, compact_bytes;
    uint32_t height;
};
inline RgbaLayout validate_rgba_layout(size_t bytes,uint32_t width,uint32_t height,uint32_t stride) {
    if(!width||!height||width>16000||height>16000||
       uint64_t(width)*height>24'000'000)
        throw std::runtime_error("invalid RGBA source dimensions");
    const size_t row=size_t(width)*4;
    if(stride<row||size_t(stride)-row>4096||uint64_t(stride)*height!=bytes)
        throw std::runtime_error("invalid RGBA source stride");
    return {row,stride,row*height,height};
}
/** The exact legacy Math.round(rgb * alpha / 255) in an integer byte domain.
 * No clamping, colour transformation or tone mapping is added. */
inline uint8_t flatten_channel(uint8_t colour,uint8_t alpha) noexcept {
    return uint8_t((unsigned(colour)*unsigned(alpha)+127u)/255u);
}
/** dst==src only for compact layouts. Otherwise dst is a distinct, completely
 * allocated destination. The caller proves both extents before this function.
 * Premultiplied/opaque source RGB already means black-background input. */
inline void normalize_rgba(const uint8_t* src, uint8_t* dst,const RgbaLayout& layout,
                           bool straight_alpha) noexcept {
    for(uint32_t y=0;y<layout.height;++y){
        const auto* in=src+y*layout.source_stride;
        auto* out=dst+y*layout.row_bytes;
        if(straight_alpha){
            for(size_t x=0;x<layout.row_bytes;x+=4){
                const uint8_t r=in[x],g=in[x+1],b=in[x+2],a=in[x+3];
                out[x]=flatten_channel(r,a);
                out[x+1]=flatten_channel(g,a);
                out[x+2]=flatten_channel(b,a);
                out[x+3]=255;
            }
        }else{
            if(out!=in)std::memcpy(out,in,layout.row_bytes);
            for(size_t x=3;x<layout.row_bytes;x+=4)out[x]=255;
        }
    }
}
}
#endif
