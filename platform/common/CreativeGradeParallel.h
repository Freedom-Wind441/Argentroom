// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CreativeGrade.h"
#include "kernels/parallel.h"
#include <atomic>
namespace ar_grade {
// Large optional creative grades are compute-heavy, unlike neutral packing.
// Reuse the repository's existing deterministic dispatcher/pool with at most
// three disjoint FP32 workers, exactly the small/export lane budget Android
// uses. Grade in place first; compact only after EVERY writer has joined.
// Never compact disjoint RGBA regions concurrently (they could alias other
// workers' still-unread FP32). The cancel callback must be thread-safe.
inline bool compact_for_render(float* owned,size_t pixels,const Controls& grade,
                               int(*cancel)(void*)=nullptr,void* user=nullptr,int limit=0){
    if(!grade.active()||pixels<2'000'000u)return compact(owned,pixels,grade,cancel,user);
    if(!owned||pixels>static_cast<size_t>(std::numeric_limits<int>::max()))return false;
    const int lanes=std::min(limit>0?std::min(limit,3):3,spk::parallel_num_threads());
    if(lanes<2)return compact(owned,pixels,grade,cancel,user);
    std::atomic<bool> stopped{false};
    spk::detail::parallel_dispatch(0,static_cast<int>(pixels),lanes,[&](int lo,int hi){
        for(int i=lo;i<hi;++i){
            if(((i-lo)&0xfff)==0){
                if(stopped.load(std::memory_order_relaxed))return;
                if(cancel&&cancel(user)){stopped.store(true,std::memory_order_relaxed);return;}
            }
            const auto j=static_cast<size_t>(i)*3;
            float rgb[3]={owned[j],owned[j+1],owned[j+2]};
            grade.apply(rgb);
            owned[j]=rgb[0];owned[j+1]=rgb[1];owned[j+2]=rgb[2];
        }
    });
    if(stopped.load(std::memory_order_relaxed)||(cancel&&cancel(user)))return false;
    return ar_display::compact(owned,pixels,cancel,user);
}
}
