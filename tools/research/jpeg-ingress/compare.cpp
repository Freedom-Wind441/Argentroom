#include "kernels/unpack_srgb.h"
#include <vector>
#include <array>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <cstring>
#include <cstdlib>
namespace oldspk {
bool unpack_srgb_oriented_band(const uint8_t*,size_t,int,int,int,int,int,bool,const float*,float*,size_t) noexcept;
}
using Fn=decltype(&spk::unpack_srgb_oriented_band);
void check(bool b,const char* m){if(!b){std::cerr<<m<<"\n";std::exit(1);}}
std::array<float,2304> terms(bool wide){
    std::array<float,2304> t{};
    const float srgb[]={.5290825f,.3303437f,.1405738f,.0982640f,.8734031f,.0283329f,.0167029f,.1176946f,.8656026f};
    const float p3[]={.645f,.2139f,.1411f,.097f,.8858f,.0172f,-.0013f,.0507f,.9506f};
    const auto* m=wide?p3:srgb;
    for(int i=0;i<256;++i){
        const float v=i/255.f;
        const float f=v<=.04045f?v/12.92f:float(std::pow((v+.055)/1.055,2.4));
        for(int c=0;c<3;++c)for(int o=0;o<3;++o)t[(c*256+i)*3+o]=m[o*3+c]*f;
    }return t;
}
int main(int argc,char** argv){
 check(argc==4,"path W H");int w=std::stoi(argv[2]),h=std::stoi(argv[3]);size_t n=size_t(w)*h;
 std::vector<uint8_t> rgba(n*4);std::ifstream f(argv[1],std::ios::binary);check(bool(f.read((char*)rgba.data(),rgba.size())),"read");
 std::vector<float> baseline(n*3),candidate(n*3);
 for(bool wide:{false,true}){auto t=terms(wide);
  for(bool flip:{false,true})for(int a:{0,90,180,270}){
   auto go=[&](Fn fn,float* p){for(int y=0,rows=std::max(1,512*1024/w);y<h;y+=rows)check(fn(rgba.data(),size_t(w)*4,w,h,y,std::min(rows,h-y),a,flip,t.data(),p,n*3),"convert");};
   go(oldspk::unpack_srgb_oriented_band,baseline.data());
   go(spk::unpack_srgb_oriented_band,candidate.data());
   check(std::memcmp(baseline.data(),candidate.data(),n*3*sizeof(float))==0,"FP32 mismatch");
   if(wide||flip)continue;
   std::vector<double> a_ms,b_ms;
   for(int r=0;r<15;++r){
    for(int v:{r%2,1-r%2}){
     auto t0=std::chrono::steady_clock::now();
     go(v?spk::unpack_srgb_oriented_band:oldspk::unpack_srgb_oriented_band,candidate.data());
     auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t0).count();
     (v?b_ms:a_ms).push_back(ms);
    }
   }
   std::sort(a_ms.begin(),a_ms.end());std::sort(b_ms.begin(),b_ms.end());
   std::cout<<"angle "<<a<<" p50 "<<a_ms[7]<<" -> "<<b_ms[7]<<" p10 "<<a_ms[1]<<" -> "<<b_ms[1]<<" p90 "<<a_ms[13]<<" -> "<<b_ms[13]<<" ms\n"<<std::flush;
  }
 }
 std::cout<<"PASS 16 full-size exact RGB8 signed-profile/dihedral pairs, "<<n*3*16<<" FP32 samples\n";
}
