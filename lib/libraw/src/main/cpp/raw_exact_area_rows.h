/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace argentroom::exact_area_rows {
enum class Result { ok, invalid, cancelled };
// Load one already-normalized, WB-adapted, ProPhoto float32 row at the
// original admitted source geometry. Each source row is loaded at most
// once, in increasing order; the loader owns color and source lifetime.
// The target must be a distinct exclusive allocation. On cancelled/error
// result discard it; a partial prefix cannot be used as a developed image.
// This path deliberately does not implement filters with spatial color
// dependency or interpret source/camera metadata.
template<class LoadRow,class Cancel>
Result reduce(float* target,size_t count,int w,int h,int tw,int th,
              LoadRow&& loadRow,Cancel&& cancelled){
    if(!target||w<1||h<1||tw<1||th<1||w>32768||h>32768||tw>w||th>h||
       (tw==w&&th==h)||uint64_t(tw)*th>std::numeric_limits<size_t>::max()/(3*sizeof(float))||
       count!=size_t(tw)*th*3)return Result::invalid;
    if(cancelled())return Result::cancelled;
    std::vector<float> row(static_cast<size_t>(w)*3U);
    std::vector<double> sums(static_cast<size_t>(tw)*4U);
    struct Footprint {double x0,x1;int first,last;};
    std::vector<Footprint> xboxes(static_cast<size_t>(tw));
    for(int x=0;x<tw;++x){
        const double x0=double(x)*w/tw,x1=double(x+1)*w/tw;
        xboxes[x]={x0,x1,int(x0),std::min(w,int(std::ceil(x1)))};
    }
    int cached=-1;
    for(int y=0;y<th;++y){
        if(cancelled())return Result::cancelled;
        std::fill(sums.begin(),sums.end(),0.);
        const double y0=double(y)*h/th,y1=double(y+1)*h/th;
        for(int iy=int(y0);iy<std::min(h,int(std::ceil(y1)));++iy){
            if(cancelled())return Result::cancelled;
            // Consecutive footprints can share exactly the final row. Keep
            // that one same transformed source row, without re-reading.
            if(cached!=iy){
                if(!loadRow(iy,row.data(),row.size()))return Result::cancelled;
                cached=iy;
            }
            const double yw=std::min(y1,iy+1.)-std::max(y0,double(iy));
            // Loop interchange does not change each individual pixel's
            // accumulation order: source y outer, source x inner. Strict
            // FP64 sums, same weight multiplication, one FP32 rounding.
            for(int x=0;x<tw;++x){
                const auto& box=xboxes[x];double* sum=sums.data()+static_cast<size_t>(x)*4;
                for(int ix=box.first;ix<box.last;++ix){
                    const double a=yw*(std::min(box.x1,ix+1.)-std::max(box.x0,double(ix)));
                    const size_t i=static_cast<size_t>(ix)*3;
                    for(int c=0;c<3;++c)sum[c]+=a*row[i+c];sum[3]+=a;
                }
            }
        }
        for(int x=0;x<tw;++x){
            const double* sum=sums.data()+static_cast<size_t>(x)*4;
            const size_t i=(static_cast<size_t>(y)*tw+x)*3;
            for(int c=0;c<3;++c)target[i+c]=static_cast<float>(sum[c]/sum[3]);
        }
    }
    return cancelled()?Result::cancelled:Result::ok;
}
}
