/*
 * Argentroom for Android — opaque sRGB bitmap ingress. GPLv3.
 */
#include "kernels/unpack_srgb.h"
#include <limits>
#include <algorithm>

// Release uses -ffast-math for the engine. The addition order here is the
// app's exact Float order, including its first rounding before adding blue.
#if defined(__clang__)
#pragma clang fp reassociate(off)
#pragma clang fp contract(off)
#elif defined(__GNUC__)
#pragma GCC optimize ("no-fast-math")
#endif

namespace spk {

bool unpack_srgb_band(const std::uint8_t* rgba, std::size_t stride,
                      int width, int height, int first_row, int rows,
                      const float* terms, float* dst, std::size_t dst_floats) noexcept {
    if (!rgba || !terms || !dst || width <= 0 || height <= 0 || first_row < 0 ||
        rows <= 0 || first_row >= height || rows > height - first_row) return false;
    const auto w = static_cast<std::size_t>(width);
    const auto h = static_cast<std::size_t>(height);
    if (w > stride / 4 || h > std::numeric_limits<std::size_t>::max() / stride ||
        w > dst_floats / 3 / h) return false;
    for (int y = first_row; y < first_row + rows; ++y) {
        const auto row = static_cast<std::size_t>(y);
        const auto* src = rgba + row * stride;
        float* out = dst + row * w * 3;
        for (int x = 0; x < width; ++x, src += 4, out += 3) {
            if (src[3] != 255) return false;
            const float* r = terms + src[0] * 3;
            const float* g = terms + (256 + src[1]) * 3;
            const float* b = terms + (512 + src[2]) * 3;
            out[0] = (r[0] + g[0]) + b[0];
            out[1] = (r[1] + g[1]) + b[1];
            out[2] = (r[2] + g[2]) + b[2];
        }
    }
    return true;
}

bool unpack_srgb_oriented_band(const std::uint8_t* rgba,std::size_t stride,
                               int width,int height,int first_row,int rows,
                               int clockwise_degrees,bool flip_h,
                               const float* terms,float* dst,std::size_t dst_floats) noexcept {
    if(clockwise_degrees==0&&!flip_h)
        return unpack_srgb_band(rgba,stride,width,height,first_row,rows,terms,dst,dst_floats);
    if(!rgba||!terms||!dst||width<=0||height<=0||first_row<0||rows<=0||
       first_row>=height||rows>height-first_row||stride==0||
       (clockwise_degrees!=0&&clockwise_degrees!=90&&clockwise_degrees!=180&&clockwise_degrees!=270))return false;
    const auto w=static_cast<std::size_t>(width),h=static_cast<std::size_t>(height);
    if(w>stride/4||h>std::numeric_limits<std::size_t>::max()/stride||w>dst_floats/3/h)return false;
    auto pixel=[&](const std::uint8_t* src,float* out) noexcept {
        if(src[3]!=255)return false;
        const float* r=terms+src[0]*3;
        const float* g=terms+(256+src[1])*3;
        const float* b=terms+(512+src[2])*3;
        out[0]=(r[0]+g[0])+b[0];out[1]=(r[1]+g[1])+b[1];out[2]=(r[2]+g[2])+b[2];
        return true;
    };
    const int end=first_row+rows;
    if(clockwise_degrees==0||clockwise_degrees==180){
        const bool upside_down=clockwise_degrees==180,reverse=upside_down!=flip_h;
        for(int y=first_row;y<end;++y){
            const auto* source=rgba+std::size_t(y)*stride;
            const auto dy=upside_down?height-1-y:y;
            for(int x=0;x<width;++x){
                const auto dx=reverse?width-1-x:x;
                if(!pixel(source+std::size_t(x)*4,dst+(std::size_t(dy)*w+dx)*3))return false;
            }
        }
        return true;
    }
    // 32×64 source tile. Each inner run makes contiguous (forward or
    // reverse) writes to destination rows; neighboring source columns
    // reuse their already admitted cache lines. No transposed FP32 plane.
    constexpr int tile_x=32,tile_y=64;
    const bool cw=clockwise_degrees==90;
    for(int yb=first_row;yb<end;){
        const int ye=yb+std::min(tile_y,end-yb);
        for(int xb=0;xb<width;){
            const int xe=xb+std::min(tile_x,width-xb);
            for(int x=xb;x<xe;++x){
                const int mx=flip_h?width-1-x:x;
                const int dy=cw?mx:width-1-mx;
                for(int y=yb;y<ye;++y){
                    const int dx=cw?height-1-y:y;
                    const auto* source=rgba+std::size_t(y)*stride+std::size_t(x)*4;
                    if(!pixel(source,dst+(std::size_t(dy)*h+dx)*3))return false;
                }
            }
            xb=xe;
        }
        yb=ye;
    }
    return true;
}

}  // namespace spk
