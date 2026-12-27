// SPDX-License-Identifier: GPL-3.0-or-later
#include "../DisplayPacking.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <sys/resource.h>
#include <vector>
#if defined(__linux__)
#include <malloc.h>
#endif
#ifdef AR_PACK_TEST_FAIL_REALLOC
// Linker injection for a genuine realloc-failure path, not a production hook.
static volatile bool fail_shrink=false;
extern "C" void* __real_realloc(void*,size_t);
extern "C" void* __wrap_realloc(void* ptr,size_t size){
    if(fail_shrink){fail_shrink=false;return nullptr;}
    return __real_realloc(ptr,size);
}
#endif
namespace {
void check(bool ok){if(!ok){std::cerr<<"display packing check failed\n";std::exit(1);}}
uint8_t reference(float v) {
    if(!std::isfinite(v))return 0;
    return static_cast<uint8_t>(std::lround(std::clamp(v,0.f,1.f)*255.f));
}
void fill(float* data,size_t pixels){
    constexpr float edge[]={-INFINITY,INFINITY,NAN,-0.f,0.f,1.f,2.f,-1.f,
        0.5f,0.5f/255.f,127.5f/255.f,254.5f/255.f,
        std::numeric_limits<float>::denorm_min(),std::numeric_limits<float>::max()};
    uint32_t x=123456789u;
    for(size_t i=0;i<pixels*3;++i){x=x*1664525u+1013904223u;
        data[i]=i%17<14?edge[i%14]:float(int32_t(x))/float(INT32_MAX);}
}
void old_pack(const float* rgb,uint8_t* rgba,size_t n){
    for(size_t i=0;i<n;++i){rgba[4*i]=reference(rgb[3*i]);rgba[4*i+1]=reference(rgb[3*i+1]);
        rgba[4*i+2]=reference(rgb[3*i+2]);rgba[4*i+3]=255;}
}
using Owner=std::unique_ptr<float,decltype(&std::free)>;
Owner owned(size_t n){return Owner(static_cast<float*>(std::malloc(n*3*sizeof(float))),&std::free);}
int should_cancel(void* p){auto* calls=static_cast<int*>(p);return --*calls<=0;}
uint64_t digest(const uint8_t* data,size_t n){uint64_t h=1469598103934665603ull;for(size_t i=0;i<n;i++){h^=data[i];h*=1099511628211ull;}return h;}
long peak(){struct rusage use{};getrusage(RUSAGE_SELF,&use);return use.ru_maxrss;}
void unit(){
    for(size_t n:{size_t(1),size_t(2),size_t(3),size_t(17),size_t(32768),size_t(32769),size_t(1'000'003)}){
        auto image=owned(n);check(bool(image));fill(image.get(),n);std::vector<uint8_t> expected(n*4);
        old_pack(image.get(),expected.data(),n);check(ar_display::compact(image.get(),n));
        check(std::memcmp(image.get(),expected.data(),expected.size())==0);
        uint8_t* packed=ar_display::shrink(image.release(),n);
        check(packed&&std::memcmp(packed,expected.data(),expected.size())==0);std::free(packed);
    }
    for(int threshold:{1,2,3,4}){
        auto image=owned(65537);check(bool(image));fill(image.get(),65537);int remaining=threshold;
        check(!ar_display::compact(image.get(),65537,should_cancel,&remaining));
    }
    std::puts("PASS seven exact RGB-to-RGBA cases (including nonfinite, near rounding and alias overlap) and four cancellation stages");
    #ifdef AR_PACK_TEST_FAIL_REALLOC
    auto image=owned(65537);check(bool(image));fill(image.get(),65537);
    std::vector<uint8_t> expected(65537*4);old_pack(image.get(),expected.data(),65537);
    check(ar_display::compact(image.get(),65537));auto old=image.release();const auto address=reinterpret_cast<uintptr_t>(old);fail_shrink=true;
    auto* output=ar_display::shrink(old,65537);check(!fail_shrink&&reinterpret_cast<uintptr_t>(output)==address);
    check(std::memcmp(output,expected.data(),expected.size())==0);std::free(output);
    std::puts("PASS real injected realloc failure returns original legal owner and exact RGBA prefix");
    #endif
}
}
int main(int argc,char**argv){
    if(argc==1){unit();return 0;}
    check(argc==3);const size_t n=std::strtoull(argv[2],nullptr,10);check(n>0&&n<=24'000'000u);
    auto input=owned(n);check(bool(input));fill(input.get(),n);
    long before=peak();auto start=std::chrono::steady_clock::now();uint8_t* output=nullptr;
    if(std::strcmp(argv[1],"old")==0){output=static_cast<uint8_t*>(std::malloc(n*4));check(output!=nullptr);old_pack(input.get(),output,n);input.reset();}
    else if(std::strcmp(argv[1],"inplace")==0){check(ar_display::compact(input.get(),n));output=ar_display::shrink(input.release(),n);check(output!=nullptr);}
    else return 2;
    double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    long after=peak();size_t capacity=0;
    #if defined(__linux__)
    capacity=malloc_usable_size(output);
    #endif
    std::printf("%s pixels=%zu time_ms=%.3f peak_before_kib=%ld peak_after_kib=%ld output_bytes=%zu malloc_usable=%zu fnv=%016llx\n",
        argv[1],n,ms,before,after,n*4,capacity,static_cast<unsigned long long>(digest(output,n*4)));
    std::free(output);
}
