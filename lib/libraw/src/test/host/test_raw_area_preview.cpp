// SPDX-License-Identifier: GPL-3.0-or-later
// Real ordinary RAW input. Reference is an independently implemented full
// processed color frame area integral, not the new row sampler.
#include "raw_decoder.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/resource.h>

using namespace argentroom;
namespace {
struct FD{int v;~FD(){if(v>=0)close(v);}};
void insist(bool ok,const char* msg){if(!ok){std::cerr<<msg<<'\n';std::exit(1);}}
long rss(){struct rusage u{};getrusage(RUSAGE_SELF,&u);return u.ru_maxrss;}
DecodeResult decode(const char* path, DecodeOptions o) {
    FD source{open(path,O_RDONLY)};char name[]="/tmp/ar-preview-proof-XXXXXX";
    FD scratch{mkstemp(name)};insist(source.v>=0&&scratch.v>=0,"read-only source and private scratch");
    unlink(name);o.inputScratchFd=scratch.v;o.admittedBytes=1000ull*1024*1024;
    return decodeFromFd(source.v,o);
}
std::vector<float> reference(const DecodeResult& full,int ow,int oh) {
    std::vector<float> dst(static_cast<size_t>(ow)*oh*3U);
    for(int y=0;y<oh;++y)for(int x=0;x<ow;++x){
        const double x0=double(x)*full.width/ow,x1=double(x+1)*full.width/ow;
        const double y0=double(y)*full.height/oh,y1=double(y+1)*full.height/oh;
        double v[3]={},weight=0;
        for(int iy=int(y0);iy<std::min(full.height,int(std::ceil(y1)));++iy) {
            const double yy=std::min(y1,iy+1.)-std::max(y0,double(iy));
            for(int ix=int(x0);ix<std::min(full.width,int(std::ceil(x1)));++ix) {
                const double a=yy*(std::min(x1,ix+1.)-std::max(x0,double(ix)));
                const size_t i=(static_cast<size_t>(iy)*full.width+ix)*3;
                for(int c=0;c<3;++c)v[c]+=a*full.rgb[i+c];
                weight+=a;
            }
        }
        const size_t i=(static_cast<size_t>(y)*ow+x)*3;
        for(int c=0;c<3;++c)dst[i+c]=static_cast<float>(v[c]/weight);
    }
    return dst;
}
bool identical(const DecodeResult& a,const DecodeResult& b) {
    return a.ok&&b.ok&&a.width==b.width&&a.height==b.height&&a.rgb.size()==b.rgb.size()&&
        !std::memcmp(a.rgb.data(),b.rgb.data(),a.rgb.size()*sizeof(float));
}
void checkFullResolutionExport(const char* path) {
    DecodeOptions o;o.halfSize=false;o.maxLongEdge=16384;
    auto baseline=decode(path,o);
    insist(baseline.ok&&baseline.width>4000&&!baseline.descriptor.halfSizeRequested,
        "actual native-size DNG, not preview output");
    o.areaPreview=true;auto candidate=decode(path,o);
    insist(!candidate.previewAreaApplied&&identical(baseline,candidate),
        "native-size full-resolution export all float bits identical");
    std::cout<<"full-resolution export "<<baseline.width<<'x'<<baseline.height
        <<" identical float bytes="<<baseline.rgb.size()*sizeof(float)<<'\n';
}
void check(const char* path, WhiteBalanceMode wb){
    DecodeOptions o;o.halfSize=true;o.whiteBalance=wb;o.temperatureK=4173.;o.tint=1.13;
    auto full=decode(path,o);insist(full.ok&&full.descriptor.processedBitsPerSample==16,"actual complete demosaic");
    const int fullW=full.width,fullH=full.height;
    o.maxLongEdge=std::max(fullW,fullH)/3;
    auto old=decode(path,o);insist(old.ok&&!old.previewAreaApplied,"legacy proxy remains default");
    o.areaPreview=true;
    auto area=decode(path,o);insist(area.ok&&area.previewAreaApplied,"actual area route");
    insist(old.width==area.width&&old.height==area.height,"same nominal proxy geometry");
    insist(old.descriptor.effectiveBitsPerSample==area.descriptor.effectiveBitsPerSample&&
        old.descriptor.outputSubsampleStep==area.descriptor.outputSubsampleStep&&
        old.descriptor.processedBitsPerSample==area.descriptor.processedBitsPerSample,"same RAW precision and nominal factor");
    const auto expected=reference(full,area.width,area.height);
    insist(expected.size()==area.rgb.size()&&!std::memcmp(expected.data(),area.rgb.data(),expected.size()*sizeof(float)),
        "complete linear FP32 rows equal full-source reference");
    insist(!identical(old,area),"real intentional anti-aliasing, not a decorative toggle");
    double rms=0.;for(size_t i=0;i<expected.size();++i){const double d=expected[i]-old.rgb[i];rms+=d*d;}
    std::cout<<"real source="<<fullW<<'x'<<fullH<<" proxy="<<area.width<<'x'<<area.height
      <<" bits="<<area.descriptor.effectiveBitsPerSample<<"->"<<area.descriptor.processedBitsPerSample
      <<" all-float-bytes="<<expected.size()*sizeof(float)<<" nearest-vs-area-RMS="<<std::sqrt(rms/expected.size())<<'\n';
    // No reduction/full output, never apply the new kernel. Export unchanged
    // even if a mistakenly carried request retains areaPreview.
    o.maxLongEdge=16384;auto exportResult=decode(path,o);
    insist(!exportResult.previewAreaApplied&&identical(full,exportResult),"complete processed half-size grid unchanged");
    full.rgb=DecodedFloatBuffer{};exportResult.rgb=DecodedFloatBuffer{};
    o.maxLongEdge=std::max(fullW,fullH)/3;o.chromaNoiseReduction=5;auto cleanupArea=decode(path,o);
    o.areaPreview=false;auto cleanupOld=decode(path,o);
    insist(!cleanupArea.previewAreaApplied&&identical(cleanupOld,cleanupArea),"spatial chrome cleanup legacy identity");
    std::atomic<bool> cancelled{true};o.areaPreview=true;o.cancelFlag=&cancelled;
    auto cancelledResult=decode(path,o);insist(!cancelledResult.ok&&cancelledResult.status==SFRAW_ERR_CANCELLED&&cancelledResult.rgb.empty(),
        "cancel publishes no partially converted frame");
}
}
int main(int argc,char**argv) {
    if(argc==4&&(!std::strcmp(argv[1],"--nearest")||!std::strcmp(argv[1],"--area"))){
        DecodeOptions o;o.halfSize=true;o.maxLongEdge=std::atoi(argv[3]);o.areaPreview=!std::strcmp(argv[1],"--area");
        auto start=std::chrono::steady_clock::now();auto result=decode(argv[2],o);
        insist(result.ok&&result.previewAreaApplied==o.areaPreview,"bench actual route");
        std::cout<<argv[1]<<" proxy="<<result.width<<'x'<<result.height<<" ms="
            <<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()
            <<" peakKiB="<<rss()<<'\n';return 0;
    }
    if(argc!=3)return 2;
    check(argv[1],WhiteBalanceMode::AsShot);
    check(argv[2],WhiteBalanceMode::Custom);
    checkFullResolutionExport(argv[1]);
    std::cout<<"PASS genuine RAW legacy/default, identical target dimensions, exact area per-pixel color reference, export, chroma fallback, cancellation\n";
}
