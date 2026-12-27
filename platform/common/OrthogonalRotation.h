/* Pure lossless orthogonal image geometry for the native bridge.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace ar_turn {
inline bool valid(int rotation) noexcept {
    return rotation==0||rotation==90||rotation==180||rotation==270;
}
inline bool swaps_axes(int degree) noexcept {return degree==90||degree==270;}
inline size_t destination(size_t src,size_t w,size_t h,int degree) noexcept {
    const size_t y=src/w,x=src-y*w;
    switch(degree){
        case 90:return x*h+(h-1-y);
        case 180:return w*h-1-src;
        case 270:return (w-1-x)*h+y;
        default:return src;
    }
}
inline size_t source(size_t dest,size_t w,size_t h,int degree) noexcept {
    return destination(dest,swaps_axes(degree)?h:w,swaps_axes(degree)?w:h,
        degree==90?270:degree==270?90:degree);
}
template<class T,size_t C>
inline bool shape(size_t w,size_t h,size_t n) noexcept {
    return w&&h&&w<=std::numeric_limits<size_t>::max()/h&&w*h==n&&
        n<=std::numeric_limits<size_t>::max()/(sizeof(T)*C);
}
// Distinct owned destination, no intermediate image. Bit copies preserve
// finite floats, signed zero and any original representation.
template<class T,size_t C,class Cancel>
bool copy(const T* in,T* out,size_t w,size_t h,size_t n,int degree,Cancel cancelled) {
    if(!in||!out||in==out||!valid(degree)||!shape<T,C>(w,h,n))return false;
    if(cancelled())return false;
    if(degree==0){std::memcpy(out,in,n*C*sizeof(T));return !cancelled();}
    for(size_t i=0;i<n;++i){
        if((i&0x7fffu)==0&&cancelled())return false;
        std::memcpy(out+destination(i,w,h,degree)*C,in+i*C,sizeof(T)*C);
    }
    return !cancelled();
}
// Only exclusive disposable storage. Rectangular 90/270 uses a visited-bit
// permutation instead of allocating another full FP32 frame. Bitmap
// allocation occurs before the first write. Any cancellation after the first
// write requires discarding this buffer; never publish a partial turn.
template<class T,size_t C,class Cancel>
bool in_place(T* data,size_t w,size_t h,size_t n,int degree,Cancel cancelled) {
    if(!data||!valid(degree)||!shape<T,C>(w,h,n))return false;
    if(cancelled())return false;
    if(degree==0)return true;
    constexpr size_t bytes=C*sizeof(T);
    if(degree==180){
        uint8_t temp[bytes];
        for(size_t i=0;i<n/2;++i){
            if((i&0x7fffu)==0&&cancelled())return false;
            T* a=data+i*C;T* b=data+(n-1-i)*C;
            std::memcpy(temp,a,bytes);std::memcpy(a,b,bytes);std::memcpy(b,temp,bytes);
        }
        return !cancelled();
    }
    std::vector<uint64_t> visited(n/64+(n%64!=0),0);
    size_t count=0;
    for(size_t i=0;i<n;++i){
        if(visited[i/64]&(uint64_t(1)<<(i%64)))continue;
        uint8_t carry[bytes],next[bytes];
        std::memcpy(carry,data+i*C,bytes);
        size_t j=i;
        do{
            if((count++&0x7fffu)==0&&cancelled())return false;
            const size_t dest=destination(j,w,h,degree);
            T* cell=data+dest*C;
            std::memcpy(next,cell,bytes);std::memcpy(cell,carry,bytes);
            std::memcpy(carry,next,bytes);
            visited[j/64]|=uint64_t(1)<<(j%64);
            j=dest;
        }while(j!=i);
    }
    return !cancelled();
}
}
