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
 ARImage a{},b{},c{};
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&a)){std::puts(ar_last_error());return 4;}
 p.film_id="kodak_portra_400";
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&b)){std::puts(ar_last_error());return 5;}
 p.fast=0;
 if(ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&c)){std::puts(ar_last_error());return 6;}
 const bool real=a.width==128&&a.height==96&&a.byte_count==pixels.size()&&b.byte_count==a.byte_count&&c.byte_count==a.byte_count&&
  std::memcmp(a.rgba,b.rgba,a.byte_count)!=0&&std::memcmp(b.rgba,pixels.data(),b.byte_count)!=0;
 auto* cancel=ar_cancel_create();ar_cancel_request(cancel);ARImage cancelled{};
 const bool stopped=ar_render(context,pixels.data(),pixels.size(),128,96,&p,cancel,&cancelled)==7&&!cancelled.rgba;
 ar_cancel_destroy(cancel);ar_image_free(&a);ar_image_free(&b);ar_image_free(&c);ar_destroy(context);
 std::printf("portable true spectral films=%s cancellation=%s\n",real?"PASS":"FAIL",stopped?"PASS":"FAIL");
 return real&&stopped?0:1;
}
