#include "ARBridge.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>
int main(int argc,char**argv){
 if(argc!=2)return 2;
 auto* context=ar_create(argv[1]);if(!context){std::puts(ar_last_error());return 3;}
 std::vector<uint8_t> pixels(128*96*4);
 for(size_t i=0;i<pixels.size()/4;++i){pixels[4*i]=i%256;pixels[4*i+1]=(i/7)%256;pixels[4*i+2]=(i/23)%256;pixels[4*i+3]=255;}
 AROptions p{};ar_default_options(&p);p.auto_exposure=0;p.grain=0;
 ARImage a{},b{},c{},tone{},paper{},repeat{},silver{};
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&a)){std::puts(ar_last_error());return 4;}
 p.film_id="kodak_portra_400";
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&b)){std::puts(ar_last_error());return 5;}
 p.fast=0;
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&c)){std::puts(ar_last_error());return 6;}
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&repeat)){std::puts(ar_last_error());return 8;}
 p.camera_shadows=75.f;p.camera_highlights=-40.f;
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&tone)){std::puts(ar_last_error());return 9;}
 p.camera_shadows=0.f;p.camera_highlights=0.f;p.print_id="fujifilm_crystal_archive_typeii";
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&paper)){std::puts(ar_last_error());return 10;}
 const bool controls=std::memcmp(c.rgba,repeat.rgba,c.byte_count)==0&&
     std::memcmp(c.rgba,tone.rgba,c.byte_count)!=0&&std::memcmp(c.rgba,paper.rgba,c.byte_count)!=0;
 p.film_id="kodak_tri_x_400";p.print_id="kodak_portra_endura";
 const bool incompatible=ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&silver)!=0&&!silver.rgba;
 p.print_id="ilford_multigrade_iv_rc";
 const bool compatible=ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&silver)==0&&silver.rgba;
 p.film_id="kodak_portra_400";p.print_id=nullptr;
 const bool real=a.width==128&&a.height==96&&a.byte_count==pixels.size()&&b.byte_count==a.byte_count&&c.byte_count==a.byte_count&&
  std::memcmp(a.rgba,b.rgba,a.byte_count)!=0&&std::memcmp(b.rgba,pixels.data(),b.byte_count)!=0;
 auto* cancel=ar_cancel_create();ar_cancel_request(cancel);ARImage cancelled{};
 const bool stopped=ar_render(context,pixels.data(),pixels.size(),128,96,&p,cancel,&cancelled)==7&&!cancelled.rgba;
 ar_cancel_destroy(cancel);ar_image_free(&a);ar_image_free(&b);ar_image_free(&c);ar_image_free(&tone);
 ar_image_free(&paper);ar_image_free(&repeat);ar_image_free(&silver);ar_destroy(context);
 std::printf("portable true spectral films=%s cancellation=%s tone/paper/cache=%s silver constraints=%s\n",
 real?"PASS":"FAIL",stopped?"PASS":"FAIL",controls?"PASS":"FAIL",compatible&&incompatible?"PASS":"FAIL");
 return real&&stopped&&controls&&compatible&&incompatible?0:1;
}
