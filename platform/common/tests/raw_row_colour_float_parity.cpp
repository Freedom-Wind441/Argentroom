// SPDX-License-Identifier: GPL-3.0-or-later
// Actual source float32 comparison of full reference decoding followed by
// exact area reduction, versus the experimental row-colour/area ingress.
#include "../../../lib/libraw/src/main/cpp/raw_decoder.h"
#include "../RawAreaCompaction.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <cstring>
#include <thread>
#include <fcntl.h>
#include <unistd.h>
#include <sys/resource.h>
namespace {
using namespace argentroom;
struct FD{int v;~FD(){if(v>=0)close(v);}};
struct Target{int w,h;bool identity=false;bool cancel=false;std::atomic<bool>* flag=nullptr;};
bool select(const void* u,int w,int h,int* tw,int* th)noexcept{
    const auto& i=*static_cast<const Target*>(u);*tw=i.identity?w:i.w;*th=i.identity?h:i.h;
    if(i.cancel)i.flag->store(true,std::memory_order_release);return true;
}
void require(bool b,const char* reason){if(!b){std::cerr<<reason<<'\n';std::exit(1);}}
long peak(){struct rusage r{};getrusage(RUSAGE_SELF,&r);return r.ru_maxrss;}
}
int main(int argc,char**argv){
    // route, source, output, width, height, wb, half, edge, chroma
    if(argc!=10)return 2;
    const std::string route=argv[1];Target target{std::atoi(argv[4]),std::atoi(argv[5])};
    std::atomic<bool> flag{false};target.flag=&flag;
    target.identity=route=="identity";target.cancel=route=="cancel";
    FD source{open(argv[2],O_RDONLY)};char name[]="/tmp/ar-row-proof-XXXXXX";FD scratch{mkstemp(name)};require(source.v>=0&&scratch.v>=0,"source and private scratch");unlink(name);
    DecodeOptions o;o.admittedBytes=1400ull*1024*1024;o.inputScratchFd=scratch.v;o.cancelFlag=&flag;
    o.whiteBalance=static_cast<WhiteBalanceMode>(std::atoi(argv[6]));o.temperatureK=4173;o.tint=1.13;
    o.halfSize=std::atoi(argv[7])!=0;o.maxLongEdge=std::atoi(argv[8]);o.chromaNoiseReduction=std::atof(argv[9]);
    const bool requested=route!="old";
    if(requested){o.areaTarget=select;o.areaTargetContext=&target;}
    const auto t=std::chrono::steady_clock::now();auto r=decodeFromFd(source.v,o);
    if(target.cancel){require(!r.ok&&r.status==SFRAW_ERR_CANCELLED&&r.rgb.empty(),"cancelled row path must publish no result");std::cout<<"PASS actual source cancellation after area geometry callback\n";return 0;}
    if(!r.ok){std::cerr<<r.status<<" "<<r.error<<'\n';return 3;}
    require(r.descriptor.processedBitsPerSample==16,"actual 16-bit processing");
    const int sourceW=r.areaSourceWidth?r.areaSourceWidth:r.width,sourceH=r.areaSourceHeight?r.areaSourceHeight:r.height;
    const bool early=r.areaSourceWidth>0;
    if(route=="new"&&o.chromaNoiseReduction==0){require(early,"expected actual streamed row output");}
    else require(!early,"unchanged/default/cleanup route must not use streaming");
    if(!early&&!target.identity&&route!="invalid"){
        require(target.w<=r.width&&target.h<=r.height,"test area fits source");
        require(ar_raw_area::compact(r.rgb.data(),r.rgb.size(),r.width,r.height,target.w,target.h)==ar_raw_area::Result::ok,"reference area");
        require(r.rgb.shrinkToCount(size_t(target.w)*target.h*3),"reference shrink");r.width=target.w;r.height=target.h;
    }
    if(target.identity||route=="invalid")require(r.width==sourceW&&r.height==sourceH,"unmodified geometry");
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
    const int32_t header[]={sourceW,sourceH,r.width,r.height,r.descriptor.effectiveBitsPerSample,r.descriptor.processedBitsPerSample,
        r.descriptor.outputSubsampleStep,r.descriptor.halfSizeRequested?1:0};
    std::ofstream f(argv[3],std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(header),sizeof(header));
    f.write(reinterpret_cast<const char*>(r.rgb.data()),r.rgb.size()*sizeof(float));f.close();require(f.good(),"complete float output");
    std::cout<<route<<" source="<<sourceW<<'x'<<sourceH<<" output="<<r.width<<'x'<<r.height<<" actualStream="<<early
       <<" bits="<<r.descriptor.effectiveBitsPerSample<<"->"<<r.descriptor.processedBitsPerSample<<" step="<<r.descriptor.outputSubsampleStep
       <<" ms="<<ms<<" peakKiB="<<peak()<<" bytes="<<r.rgb.size()*sizeof(float)<<'\n';
}
