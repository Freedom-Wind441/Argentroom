#include "../OrthogonalRotation.h"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <vector>
static void cases(){
  size_t groups=0,pixels=0;
  for(size_t w=1;w<=37;++w)for(size_t h=1;h<=31;++h){
    const size_t n=w*h;
    std::vector<uint32_t> src(n*3),want(n*3),actual;
    // Independent coordinates, exactly original bit representation.
    for(size_t i=0;i<src.size();++i)src[i]=uint32_t(i*2654435761u);
    for(int deg:{0,90,180,270}){
      size_t dw=(deg==90||deg==270)?h:w,dh=(deg==90||deg==270)?w:h;
      for(size_t y=0;y<dh;++y)for(size_t x=0;x<dw;++x){
        size_t sx=x,sy=y;
        if(deg==90){sx=y;sy=h-1-x;}
        if(deg==180){sx=w-1-x;sy=h-1-y;}
        if(deg==270){sx=w-1-y;sy=x;}
        for(size_t c=0;c<3;++c)want[(y*dw+x)*3+c]=src[(sy*w+sx)*3+c];
        assert(ar_turn::source(y*dw+x,w,h,deg)==sy*w+sx);
      }
      actual=src;assert((ar_turn::in_place<uint32_t,3>(actual.data(),w,h,n,deg,[]{return false;})));
      assert(actual==want);
      actual.assign(n*3,0);assert((ar_turn::copy<uint32_t,3>(src.data(),actual.data(),w,h,n,deg,[]{return false;})));
      assert(actual==want);++groups;pixels+=n;
    }
  }
  std::vector<float> cancellation(1000*1000*3);
  int calls=0;assert(!(ar_turn::in_place<float,3>(cancellation.data(),1000,1000,1000000,90,[&]{return ++calls>3;})));
  assert(!(ar_turn::in_place<float,3>(cancellation.data(),1000,1000,1000000,45,[]{return false;})));
  assert(!(ar_turn::in_place<float,3>(cancellation.data(),1000,1000,999999,90,[]{return false;})));
  std::cout<<"PASS "<<groups<<" shapes x rotations "<<pixels<<" input pixels; exact source and inverse mappings; cancellation, invalid shape and turn rejection\n";
}
int main(int argc,char**argv){
  if(argc<2){cases();return 0;}
  size_t w=std::stoull(argv[1]),h=std::stoull(argv[2]),n=w*h;bool own=std::string(argv[3])=="inplace";
  std::vector<float> a(n*3),b;
  for(size_t i=0;i<a.size();++i)a[i]=float(i%1021)/1021.0f;
  if(!own)b.resize(n*3);
  const auto start=std::chrono::steady_clock::now();
  bool ok=own?ar_turn::in_place<float,3>(a.data(),w,h,n,90,[]{return false;}):ar_turn::copy<float,3>(a.data(),b.data(),w,h,n,90,[]{return false;});
  assert(ok);const auto& result=own?a:b;
  for(size_t dest=0;dest<n;dest+=37){size_t src=ar_turn::source(dest,w,h,90);for(size_t c=0;c<3;++c)assert(result[dest*3+c]==float((src*3+c)%1021)/1021.0f);}
  std::cout<<w<<"x"<<h<<" "<<argv[3]<<" 90 degrees "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" sec (includes verification)\n";
}
