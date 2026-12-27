// SPDX-License-Identifier: GPL-3.0-or-later
#include "../RawAreaCompaction.h"
#include "../../../lib/libraw/src/main/cpp/raw_decoder.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include <chrono>
#include <sys/resource.h>
#include <cmath>
#include <limits>
#if defined(__linux__)
#include <malloc.h>
#endif
#ifdef AR_AREA_TEST_FAIL_REALLOC
static volatile bool fail_shrink=false;
extern "C" void* __real_realloc(void*,size_t);
extern "C" void* __wrap_realloc(void* p,size_t n){
    if(fail_shrink){fail_shrink=false;return nullptr;}return __real_realloc(p,n);
}
#endif
namespace {
using Buffer=argentroom::DecodedFloatBuffer;
using ar_raw_area::Result;
void check(bool yes){if(!yes){std::fputs("area compaction assertion failed\n",stderr);std::exit(1);}}
uint32_t rng(uint32_t& state){state=state*1664525u+1013904223u;return state;}
void fill(float* p,size_t n){
    uint32_t s=0x3e39021;
    const float edge[]={0.f,-0.f,0.001f,-0.01f,1.f,4.3f,-3.1f,0x1p-120f,0x1p-149f,
      std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
    for(size_t i=0;i<n;++i){auto q=rng(s);p[i]=i%29<11?edge[i%29]:float(int32_t(q))/float(INT32_MAX);}
}
// Deliberately preserve the previous separate-buffer implementation as an
// independent oracle. Do not use the implementation to generate expectations.
void original(const float* rgb,float* out,int w,int h,int nw,int nh){
    if(w==nw&&h==nh){std::memcpy(out,rgb,size_t(w)*h*3*sizeof(float));return;}
    for(int y=0;y<nh;++y){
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
            for(int c=0;c<3;++c)out[i+c]=static_cast<float>(sum[c]/weight);
        }
    }
}
void parity(int w,int h,int nw,int nh){
    Buffer in;in.allocateUninitialized(size_t(w)*h*3);fill(in.data(),in.size());
    const size_t target=size_t(nw)*nh*3;std::vector<float> expected(target);
    original(in.data(),expected.data(),w,h,nw,nh);
    check(ar_raw_area::compact(in.data(),in.size(),w,h,nw,nh)==Result::ok);
    check(std::memcmp(in.data(),expected.data(),target*sizeof(float))==0);check(in.shrinkToCount(target));
    check(in.size()==target&&std::memcmp(in.data(),expected.data(),target*sizeof(float))==0);
}
int cancel(void* u){return --*static_cast<int*>(u)<=0;}
void unit(){
    int n=0;
    for(int w=1;w<=15;++w)for(int h=1;h<=15;++h)
        for(int nw=1;nw<=w;++nw)for(int nh=1;nh<=h;++nh){parity(w,h,nw,nh);++n;}
    uint32_t s=0xf7ce36;
    for(int i=0;i<200;++i){int w=1+rng(s)%97,h=1+rng(s)%101,nw=1+rng(s)%w,nh=1+rng(s)%h;parity(w,h,nw,nh);++n;}
    for(auto dims : {std::array<int,4>{8191,1,8190,1},{1,8191,1,8190},{3001,23,2999,23},{23,3001,23,2999},{4033,303,4032,302},{99,99,1,1}}){
        parity(dims[0],dims[1],dims[2],dims[3]);++n;
    }
    for(int c=1;c<=4;++c){Buffer in;in.allocateUninitialized(17*7*3);fill(in.data(),in.size());int left=c;
        check(ar_raw_area::compact(in.data(),in.size(),17,7,5,3,cancel,&left)==Result::cancelled);}
    Buffer invalid;invalid.allocateUninitialized(7*11*3);fill(invalid.data(),invalid.size());
    std::vector<float> unchanged(invalid.data(),invalid.data()+invalid.size());
    check(ar_raw_area::compact(invalid.data(),invalid.size(),7,11,8,5)==Result::invalid);
    check(ar_raw_area::compact(invalid.data(),invalid.size()-1,7,11,5,5)==Result::invalid);
    check(ar_raw_area::compact(invalid.data(),invalid.size(),7,11,0,5)==Result::invalid);
    check(std::memcmp(invalid.data(),unchanged.data(),invalid.size()*sizeof(float))==0);
    check(!invalid.shrinkToCount(0)&&!invalid.shrinkToCount(invalid.size()+1));
    std::printf("PASS %d full bit-exact geometries (exhaustive small, equal axes, near-unity, narrow/odd, fractional overlaps, negative/subnormal/extreme linear inputs); 4 cancellation positions; invalid requests unchanged\n",n);
#ifdef AR_AREA_TEST_FAIL_REALLOC
    Buffer in;in.allocateUninitialized(79*83*3);fill(in.data(),in.size());
    const size_t target=37*43*3;std::vector<float> out(target);original(in.data(),out.data(),79,83,37,43);
    check(ar_raw_area::compact(in.data(),in.size(),79,83,37,43)==Result::ok);
    auto old=in.data();auto oldSize=in.size();fail_shrink=true;check(!in.shrinkToCount(target));
    check(!fail_shrink&&old==in.data()&&oldSize==in.size());
    check(std::memcmp(in.data(),out.data(),target*sizeof(float))==0);
    Buffer fallback;fallback.allocateUninitialized(target);std::memcpy(fallback.data(),in.data(),target*sizeof(float));
    in=std::move(fallback);check(in.size()==target&&std::memcmp(in.data(),out.data(),target*sizeof(float))==0);
    std::puts("PASS injected realloc failure retains valid prefix and unique ownership; copied only computed target, no reprocessing");
#endif
}
long peak(){struct rusage u{};getrusage(RUSAGE_SELF,&u);return u.ru_maxrss;}
uint64_t digest(const float* p,size_t n){uint64_t h=1469598103934665603ull;const auto* bytes=reinterpret_cast<const unsigned char*>(p);for(size_t i=0;i<n*sizeof(float);++i){h^=bytes[i];h*=1099511628211ull;}return h;}
}
int main(int argc,char** argv){
    if(argc==1){unit();return 0;}
    check(argc==6);
    int w=std::atoi(argv[2]),h=std::atoi(argv[3]),nw=std::atoi(argv[4]),nh=std::atoi(argv[5]);
    check(w>0&&h>0&&nw>0&&nh>0&&nw<=w&&nh<=h&&uint64_t(w)*h<=52'000'000);
    Buffer in;in.allocateUninitialized(size_t(w)*h*3);fill(in.data(),in.size());
    auto before=peak();auto t=std::chrono::steady_clock::now();size_t target=size_t(nw)*nh*3;
    try{
        if(std::strcmp(argv[1],"old")==0){Buffer scaled;scaled.allocateUninitialized(target);original(in.data(),scaled.data(),w,h,nw,nh);in=std::move(scaled);}
        else if(std::strcmp(argv[1],"compact")==0){check(ar_raw_area::compact(in.data(),in.size(),w,h,nw,nh)==Result::ok);
            if(!in.shrinkToCount(target)){Buffer scaled;scaled.allocateUninitialized(target);std::memcpy(scaled.data(),in.data(),target*sizeof(float));in=std::move(scaled);}}
        else return 2;
    }catch(const std::bad_alloc&){std::puts("allocation failed, no result published");return 3;}
    auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    size_t capacity=0;
#if defined(__linux__)
    capacity=malloc_usable_size(in.data());
#endif
    check(in.size()==target);
    std::printf("%s %dx%d -> %dx%d ms=%.3f peak-before-KiB=%ld peak-after-KiB=%ld target=%zu capacity=%zu digest=%016llx\n",argv[1],w,h,nw,nh,elapsed,before,peak(),target*sizeof(float),capacity,static_cast<unsigned long long>(digest(in.data(),in.size())));
}
