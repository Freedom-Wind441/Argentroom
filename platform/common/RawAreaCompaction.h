/* Argentroom — exact area downsampling of uniquely owned decoded RGB. GPL-3.0-or-later. */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace ar_raw_area {
enum class Result { ok, invalid, cancelled };
using Cancel = int(*)(void*);
// The source is an exclusive, transient decoded pixel allocation. Never pass
// a shared RAW cache, source mapping, or a view. Dimensions are real pixels;
// enlargement is deliberately rejected. On cancellation the whole transient
// allocation must be discarded, not published or subsequently re-rendered.
inline Result compact(float* rgb,size_t count,int w,int h,int nw,int nh,
                      Cancel cancelled=nullptr,void* user=nullptr) noexcept {
    if(!rgb || w<1||h<1||nw<1||nh<1||nw>w||nh>h||w>32768||h>32768)
        return Result::invalid;
    const uint64_t pixels=uint64_t(w)*h;
    if(pixels>std::numeric_limits<size_t>::max()/(3*sizeof(float)) || count!=size_t(pixels)*3)
        return Result::invalid;
    if(nw==w&&nh==h)return cancelled&&cancelled(user)?Result::cancelled:Result::ok;
    // For destination j=y*nw+x the smallest source index is
    // floor(y*h/nh)*w + floor(x*w/nw) >= y*w+x >= j.
    // Hence all PREVIOUS written indices <j are strictly before any source
    // footprint needed by j, including fractional overlap, equal axes,
    // odd dimensions, and final edges. Read every source RGB component for
    // this footprint into doubles before writing its destination prefix.
    // The bounded integer products are exactly representable in a double;
    // when an axis has scale exactly 1 its quotient is exact; otherwise the
    // gap from the destination integer is >=1/32768 (well beyond its ULP).
    // Retain the baseline's exact iteration, weighting, sum and rounding.
    for(int y=0;y<nh;++y){
        if(cancelled&&cancelled(user))return Result::cancelled;
        const double y0=double(y)*h/nh,y1=double(y+1)*h/nh;
        for(int x=0;x<nw;++x){
            const double x0=double(x)*w/nw,x1=double(x+1)*w/nw;
            double sum[3]={},weight=0.;
            for(int iy=int(y0);iy<std::min(h,int(std::ceil(y1)));++iy)
            for(int ix=int(x0);ix<std::min(w,int(std::ceil(x1)));++ix){
                double a=(std::min(y1,iy+1.)-std::max(y0,double(iy)))*
                         (std::min(x1,ix+1.)-std::max(x0,double(ix)));
                size_t i=(static_cast<size_t>(iy)*w+ix)*3;
                for(int c=0;c<3;++c)sum[c]+=a*rgb[i+c];weight+=a;
            }
            size_t i=(static_cast<size_t>(y)*nw+x)*3;
            for(int c=0;c<3;++c)rgb[i+c]=static_cast<float>(sum[c]/weight);
        }
    }
    return cancelled&&cancelled(user)?Result::cancelled:Result::ok;
}
}
