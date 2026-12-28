// SPDX-License-Identifier: GPL-3.0-or-later
// Actual same-file C++ host proof. The baseline is the existing public LibRaw
// dcraw_make_mem_image exact-area path, not an approximate reference filter.
#include "raw_decoder.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>
using namespace argentroom;
namespace sfraw::test {
void setProcessedAreaRowObserverForTest(void (*observer)(void*), void* context) noexcept;
}
namespace {
struct Fd{int value;~Fd(){if(value>=0)close(value);}};
void require(bool ok,const char* label){if(!ok){std::cerr<<"FAIL "<<label<<'\n';std::exit(1);}}
long peak(){struct rusage usage{};getrusage(RUSAGE_SELF,&usage);return usage.ru_maxrss;}
DecodeResult decode(const char* name,DecodeOptions opts){
    Fd src{open(name,O_RDONLY)};char tmp[]="/tmp/ar-direct-area-XXXXXX";Fd scratch{mkstemp(tmp)};
    require(src.value>=0&&scratch.value>=0,"read-only original / private scratch");
    unlink(tmp);opts.inputScratchFd=scratch.value;
    if(opts.admittedBytes==0)opts.admittedBytes=2500ull*1024*1024;
    auto r=decodeFromFd(src.value,opts);
    if(!r.ok&&r.status!=SFRAW_ERR_CANCELLED)std::cerr<<r.error<<'\n';
    return r;
}
bool exact(const DecodeResult& a,const DecodeResult& b){
    return a.ok&&b.ok&&a.width==b.width&&a.height==b.height&&a.colorSpace==b.colorSpace&&
        a.descriptor.processedBitsPerSample==b.descriptor.processedBitsPerSample&&
        a.descriptor.effectiveBitsPerSample==b.descriptor.effectiveBitsPerSample&&
        a.descriptor.outputSubsampleStep==b.descriptor.outputSubsampleStep&&
        a.rgb.size()==b.rgb.size()&&!std::memcmp(a.rgb.data(),b.rgb.data(),a.rgb.size()*sizeof(float));
}
uint64_t byteDigest(const DecodeResult& v){
    const auto* bytes=reinterpret_cast<const uint8_t*>(v.rgb.data());uint64_t d=1469598103934665603ULL;
    for(size_t i=0;i<v.rgb.size()*sizeof(float);++i){d^=bytes[i];d*=1099511628211ULL;}
    return d;
}
void compare(const char* name,bool half,WhiteBalanceMode wb){
    DecodeOptions o;o.halfSize=half;o.maxLongEdge=768;o.areaPreview=true;o.whiteBalance=wb;o.temperatureK=4173.;o.tint=1.13;
    auto old=decode(name,o);require(old.previewAreaApplied&&!old.directProcessedAreaRowsApplied,"real baseline exact area");
    o.directProcessedAreaRows=true;
    auto candidate=decode(name,o);require(candidate.previewAreaApplied&&candidate.directProcessedAreaRowsApplied,"actual direct rows, no fallback");
    require(exact(old,candidate),"complete actual FP32 source equality");
    std::cout<<"PASS direct "<<name<<" half="<<half<<" WB="<<static_cast<int>(wb)<<" proxy="<<candidate.width<<"x"<<candidate.height
        <<" actual_float_bytes="<<candidate.rgb.size()*sizeof(float)<<" digest="<<byteDigest(candidate)<<'\n';
}
void lifecycle(const char* name){
    DecodeOptions o;o.areaPreview=true;o.directProcessedAreaRows=true;o.maxLongEdge=768;
    // Deterministically cancel *after* actual direct native rows have been read,
    // so neither the RAW-store cancellation nor the preflight can stand in.
    struct State { std::atomic<bool> canceled{false}; int rows=0; } state;
    o.cancelFlag=&state.canceled;
    sfraw::test::setProcessedAreaRowObserverForTest([](void* context){
        auto& s=*static_cast<State*>(context);
        if(++s.rows==3)s.canceled.store(true,std::memory_order_release);
    },&state);
    auto c=decode(name,o);
    sfraw::test::setProcessedAreaRowObserverForTest(nullptr,nullptr);
    require(state.rows==3&&!c.ok&&c.status==SFRAW_ERR_CANCELLED&&c.rgb.empty()&&
        !c.directProcessedAreaRowsApplied&&!c.previewAreaApplied,"cancel inside real area rows discards output");
    o.cancelFlag=nullptr;
    auto good=decode(name,o);
    require(good.ok&&good.directProcessedAreaRowsApplied,"fresh decode succeeds after canceled ownership");
    o.admittedBytes=1;
    auto low=decode(name,o);
    o.directProcessedAreaRows=false;
    auto oldLow=decode(name,o);
    // The established 64-bit decoder has a 12 MiPixel floor. A small input
    // may still fit it; larger inputs must retain exactly the baseline refusal.
    if(oldLow.ok)require(exact(oldLow,low)&&low.directProcessedAreaRowsApplied,
                        "low admission retains 12 MiPixel floor and old pixels");
    else require(!low.ok&&low.status==oldLow.status&&low.rgb.empty()&&
                 !low.directProcessedAreaRowsApplied,"low admission refuses as before");
    std::cout<<"PASS in-row cancel="<<state.rows<<" subsequent decode low-accepted="
             <<low.ok<<" low-status="<<low.status<<" "<<name<<'\n';
}
void fallback(const char* name){
    DecodeOptions o;o.halfSize=true;o.areaPreview=true;o.maxLongEdge=8192;
    auto a=decode(name,o);o.directProcessedAreaRows=true;auto b=decode(name,o);
    require(exact(a,b)&&!b.directProcessedAreaRowsApplied&&!b.previewAreaApplied,"no-reduction export remains public bitmap");
    a.rgb=DecodedFloatBuffer{};b.rgb=DecodedFloatBuffer{};
    o.maxLongEdge=768;o.chromaNoiseReduction=5.;o.directProcessedAreaRows=false;
    a=decode(name,o);o.directProcessedAreaRows=true;b=decode(name,o);
    require(exact(a,b)&&!b.directProcessedAreaRowsApplied,"spatial cleanup remains legacy");
    std::atomic<bool> cancel{true};o.cancelFlag=&cancel;o.chromaNoiseReduction=0.;
    auto c=decode(name,o);require(!c.ok&&c.status==SFRAW_ERR_CANCELLED&&c.rgb.empty(),"cancel leaves no partial output");
    std::cout<<"PASS full/cleanup/cancel remain exact "<<name<<'\n';
}
}
int main(int argc,char** argv){
    if(argc==3&&!std::strcmp(argv[1],"--lifecycle")){
        lifecycle(argv[2]);return 0;
    }
    if(argc==5&&(!std::strcmp(argv[1],"--old")||!std::strcmp(argv[1],"--direct"))){
        DecodeOptions o;o.areaPreview=true;o.maxLongEdge=std::atoi(argv[3]);o.halfSize=std::atoi(argv[4])!=0;
        o.directProcessedAreaRows=!std::strcmp(argv[1],"--direct");
        auto start=std::chrono::steady_clock::now();auto r=decode(argv[2],o);
        require(r.ok&&r.previewAreaApplied&&r.directProcessedAreaRowsApplied==o.directProcessedAreaRows,"actual bench route");
        std::cout<<argv[1]<<" file="<<argv[2]<<" half="<<o.halfSize<<" proxy="<<r.width<<"x"<<r.height<<" digest="<<byteDigest(r)
          <<" peakKiB="<<peak()<<" ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
        return 0;
    }
    require(argc>=2,"provide verified RAW paths");
    for(int i=1;i<argc;++i){
        compare(argv[i],true,WhiteBalanceMode::AsShot);
        compare(argv[i],true,WhiteBalanceMode::Custom);
        if(i<=2)compare(argv[i],false,WhiteBalanceMode::AsShot);
    }
    fallback(argv[1]);
}
