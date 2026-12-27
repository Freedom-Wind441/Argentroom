// SPDX-License-Identifier: GPL-3.0-or-later
// Exact integer EXIF geometry combined with the real opaque RGB8 ingress.
#include "kernels/unpack_srgb.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>
#if defined(__linux__)
#include <sys/resource.h>
#endif
namespace {
void require(bool v,const char* msg){if(!v){std::cerr<<msg<<'\n';std::exit(1);}}
using Free=decltype(&std::free);
template<class T> using Ptr=std::unique_ptr<T,Free>;
template<class T> Ptr<T> allocate(size_t n){
    Ptr<T> p(static_cast<T*>(std::malloc(n*sizeof(T))),std::free);require(bool(p),"allocation");return p;
}
std::array<float,spk::kSrgbTerms> terms(bool wide=false){
    std::array<float,spk::kSrgbTerms> t{};
    const float srgb[]={.5290825f,.3303437f,.1405738f,.0982640f,.8734031f,.0283329f,.0167029f,.1176946f,.8656026f};
    const float p3[]={.645f,.2139f,.1411f,.097f,.8858f,.0172f,-.0013f,.0507f,.9506f};
    const auto* m=wide?p3:srgb; // signed wide-gamut contributions; no gamut clipping
    for(int i=0;i<256;++i){
        const float v=i/255.f;
        const float f=v<=.04045f?v/12.92f:float(std::pow((v+.055)/1.055,2.4));
        for(int c=0;c<3;++c)for(int o=0;o<3;++o)t[(c*256+i)*3+o]=m[o*3+c]*f;
    }return t;
}
// Independent destination->source transform, unlike production source->dest.
std::pair<int,int> sourceAt(int x,int y,int w,int h,int degrees,bool mirror){
    int sx=x,sy=y;
    switch(degrees){
        case 90:sx=y;sy=h-1-x;break;
        case 180:sx=w-1-x;sy=h-1-y;break;
        case 270:sx=w-1-y;sy=x;break;
    }
    if(mirror)sx=w-1-sx;
    return {sx,sy};
}
void referenceRotate(const float* src,float* dst,int w,int h,int degrees,bool mirror){
    const bool swap=degrees==90||degrees==270;const int ow=swap?h:w,oh=swap?w:h;
    // A tiled opaque-word copy, not deliberately slow per-pixel floating math.
    for(int yb=0;yb<oh;yb+=64)for(int xb=0;xb<ow;xb+=64)
      for(int y=yb;y<std::min(oh,yb+64);++y)for(int x=xb;x<std::min(ow,xb+64);++x){
        auto [sx,sy]=sourceAt(x,y,w,h,degrees,mirror);
        std::memcpy(dst+(size_t(y)*ow+x)*3,src+(size_t(sy)*w+sx)*3,3*sizeof(float));
      }
}
void prove(const uint8_t* data,size_t stride,int w,int h,bool wide){
    auto t=terms(wide);const size_t n=size_t(w)*h*3;
    auto base=allocate<float>(n),out=allocate<float>(n+2),want=allocate<float>(n);
    require(spk::unpack_srgb_band(data,stride,w,h,0,h,t.data(),base.get(),n),"baseline color");
    const int exifDegrees[]={0,0,180,180,270,90,90,270};
    const bool exifMirror[]={false,true,false,true,true,false,true,false};
    // Test every EXIF and user-turn combination separately; same arithmetic,
    // signed values, odd strides, source bands in reverse order, guard bytes.
    for(int tag=0;tag<8;++tag)for(int manual=0;manual<360;manual+=90){
      const int degrees=(exifDegrees[tag]+manual)%360;const bool mirror=exifMirror[tag];
      referenceRotate(base.get(),want.get(),w,h,degrees,mirror);
      std::fill_n(out.get(),n+2,-891.f);
      const int band=std::max(1,std::min(h,512*1024/w));
      for(int end=h;end>0;){
        int y=std::max(0,end-band);
        require(spk::unpack_srgb_oriented_band(data,stride,w,h,y,end-y,degrees,mirror,t.data(),out.get()+1,n),"actual oriented source band");
        end=y;
      }
      require(!std::memcmp(out.get()+1,want.get(),n*sizeof(float)),"FP32 bits differ after EXIF/manual transform");
      // On small fixtures, a private partial band may only touch the correct
      // destination pixels. This also tests row/channel bounds on 1px axes.
      if(n<100000){
        const int y=h/2;
        std::fill_n(out.get()+1,n,-891.f);
        require(spk::unpack_srgb_oriented_band(data,stride,w,h,y,1,degrees,mirror,t.data(),out.get()+1,n),"partial band");
        const bool swap=degrees==90||degrees==270;const int ow=swap?h:w,oh=swap?w:h;
        for(int dy=0;dy<oh;++dy)for(int dx=0;dx<ow;++dx){
          auto [sx,sy]=sourceAt(dx,dy,w,h,degrees,mirror);
          const size_t i=(size_t(dy)*ow+dx)*3;
          for(int c=0;c<3;c++)require(out.get()[i+c+1]==(sy==y?want.get()[i+c]:-891.f),"partial source band changed unrelated destination");
        }
      }
      require(out.get()[0]==-891.f&&out.get()[n+1]==-891.f,"write outside destination");
    }
}
Ptr<uint8_t> read(const char* path,size_t bytes){
    auto p=allocate<uint8_t>(bytes);std::ifstream f(path,std::ios::binary);
    f.read(reinterpret_cast<char*>(p.get()),bytes);require(f.gcount()==static_cast<std::streamsize>(bytes),"RGBA source length");
    char extra;require(!f.get(extra),"unexpected input tail");return p;
}
}
int main(int argc,char** argv){
    if(argc==8&&std::string(argv[1])=="--bench"){
      const int w=std::stoi(argv[3]),h=std::stoi(argv[4]),degrees=std::stoi(argv[6]);const bool mirror=std::stoi(argv[7])!=0;
      const bool fused=std::string(argv[5])=="fused";
      require(w>=1&&h>=1&&(degrees==90||degrees==180||degrees==270||degrees==0),"benchmark geometry");
      const size_t px=size_t(w)*h,n=px*3;auto t=terms();auto raw=read(argv[2],px*4);
      auto start=std::chrono::steady_clock::now();
      auto output=Ptr<float>(nullptr,std::free);
      const int band=std::max(1,std::min(h,512*1024/w));
      if(fused){
        output=allocate<float>(n);
        for(int y=0;y<h;y+=band)
          require(spk::unpack_srgb_oriented_band(raw.get(),size_t(w)*4,w,h,y,std::min(band,h-y),degrees,mirror,t.data(),output.get(),n),"fused bench");
        raw.reset();
      }else{
        auto intermediate=allocate<float>(n);
        for(int y=0;y<h;y+=band)
          require(spk::unpack_srgb_band(raw.get(),size_t(w)*4,w,h,y,std::min(band,h-y),t.data(),intermediate.get(),n),"two-pass bench");
        raw.reset(); // same lifetime as the production legacy Bitmap
        output=allocate<float>(n);referenceRotate(intermediate.get(),output.get(),w,h,degrees,mirror);
      }
      const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
      // Touch all actual output words after the timed stage, identical digest.
      uint64_t checksum=14695981039346656037ull;
      const auto* bytes=reinterpret_cast<const unsigned char*>(output.get());
      for(size_t k=0;k<n*sizeof(float);++k){checksum^=bytes[k];checksum*=1099511628211ull;}
#if defined(__linux__)
      rusage usage{};getrusage(RUSAGE_SELF,&usage);
      std::cout<<(fused?"fused":"two-pass")<<" "<<w<<"x"<<h<<" rot="<<degrees<<" flip="<<mirror
               <<" stage_ms="<<elapsed<<" max_rss_KiB="<<usage.ru_maxrss<<" hash64="<<std::hex<<checksum<<"\n";
#else
      std::cout<<(fused?"fused":"two-pass")<<" stage_ms="<<elapsed<<" hash64="<<std::hex<<checksum<<"\n";
#endif
      return 0;
    }
    const std::pair<int,int> sizes[]={{1,1},{1,71},{73,1},{7,11},{17,23},{35,67},{231,127},{513,257}};
    for(auto [w,h]:sizes){
      const size_t stride=size_t(w)*4+13;std::vector<uint8_t> data(stride*h,173);
      uint32_t seed=0x5b7fe321u;
      for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        auto* p=data.data()+size_t(y)*stride+x*4;
        for(int c=0;c<3;++c){seed=1664525u*seed+1013904223u;p[c]=uint8_t(seed>>24);}p[3]=255;
      }
      prove(data.data(),stride,w,h,false);prove(data.data(),stride,w,h,true);
    }
    auto t=terms();std::array<uint8_t,4*21> data{};std::array<float,3*21> out{};
    std::fill(data.begin(),data.end(),255);
    auto call=[&](int y,int count,int degrees,size_t stride,size_t n){
      return spk::unpack_srgb_oriented_band(data.data(),stride,7,3,y,count,degrees,true,t.data(),out.data(),n);
    };
    require(!call(-1,1,90,28,63)&&!call(0,0,90,28,63)&&!call(2,2,90,28,63),"invalid row band");
    require(!call(0,3,91,28,63)&&!call(0,3,90,27,63)&&!call(0,3,90,0,63)&&
            !call(0,3,90,std::numeric_limits<size_t>::max(),63)&&!call(0,3,90,28,62),"invalid geometry/size");
    data.back()=254;require(!call(0,3,90,28,63),"late nonopaque rejection");
    if(argc==4){const int w=std::stoi(argv[2]),h=std::stoi(argv[3]);auto real=read(argv[1],size_t(w)*h*4);
      prove(real.get(),size_t(w)*4,w,h,false);prove(real.get(),size_t(w)*4,w,h,true);
      std::cout<<"PASS real decoded JPEG "<<w<<"x"<<h<<", 64 orientation/profile combinations\n";
    }
    std::cout<<"PASS 512 tiny/odd geometry and signed-profile combinations, exact FP32, bounds and nonopaque refusal\n";
}
