#include "ARBridge.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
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
 // Three standard JPEG encodings, all actually developed by the shared
 // engine. Test the wide paths against the separate float-ingress route,
 // never an sRGB-clipped approximation or a fake UI colour switch.
 p.film_id="fujifilm_velvia_100";p.fast=1;p.auto_exposure=0;p.grain=0;p.frame_format=nullptr;
 ARImage jpegStd{},jpegAlias{},p3{},adobe{},p3Reference{},adobeReference{},badColor{};
 bool colors=ar_render_jpeg_srgb(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&jpegStd)==0&&
   ar_render_jpeg_color(context,pixels.data(),pixels.size(),128,96,1,&p,nullptr,&jpegAlias)==0&&
   jpegStd.byte_count==jpegAlias.byte_count&&std::memcmp(jpegStd.rgba,jpegAlias.rgba,jpegStd.byte_count)==0;
 colors=colors&&ar_render_jpeg_color(context,pixels.data(),pixels.size(),128,96,2,&p,nullptr,&p3)==0&&
   ar_render_jpeg_color(context,pixels.data(),pixels.size(),128,96,3,&p,nullptr,&adobe)==0;
 auto oracle=[&](bool adobeRgb, ARImage* result){
    std::vector<float> packed(128*96*4);
    auto decode=[&](double x){return adobeRgb?std::pow(x,563.0/256.0):(x<=0.04045?x/12.92:std::pow((x+0.055)/1.055,2.4));};
    // Independent double matrix derived from standard D65 primary xy.
    const double matrixP3[]={1.22494017628056,-0.22494017628056,0,
       -0.04205695470969,1.04205695470969,0,
       -0.01963755459033,-0.07863604555063,1.09827360014097};
    const double matrixAdobe[]={1.39835574396078,-0.39835574396078,0,0,1,0,
       0,-0.042928989337,1.042928989337};
    auto* m=adobeRgb?matrixAdobe:matrixP3;
    for(size_t i=0;i<pixels.size()/4;i++){
        double rgb[]={decode(pixels[4*i]/255.),decode(pixels[4*i+1]/255.),decode(pixels[4*i+2]/255.)};
        for(int c=0;c<3;c++)packed[4*i+c]=float(m[c*3]*rgb[0]+m[c*3+1]*rgb[1]+m[c*3+2]*rgb[2]);
        packed[4*i+3]=1.f;
    }
    auto rc=ar_pack_linear_romm(packed.data(),packed.size());
    if(rc)return false;
    return ar_render_linear_romm(context,packed.data(),128*96*3,128,96,&p,nullptr,result)==0;
 };
 colors=colors&&oracle(false,&p3Reference)&&oracle(true,&adobeReference);
 auto compare=[&](const ARImage& candidate,const ARImage& reference){
    if(!candidate.rgba||!reference.rgba||candidate.byte_count!=reference.byte_count)return false;
    size_t changed=0;int maxError=0;
    for(size_t i=0;i<candidate.byte_count;i++){
        int err=std::abs(int(candidate.rgba[i])-int(reference.rgba[i]));
        changed+=(err!=0);maxError=std::max(maxError,err);
    }
    std::printf("JPEG wide-gamut independent float path changed=%zu/%zu max byte error=%d\n",
        changed,candidate.byte_count,maxError);
    return maxError<=1&&changed<candidate.byte_count/100;
 };
 colors=colors&&compare(p3,p3Reference)&&compare(adobe,adobeReference)&&
   std::memcmp(jpegStd.rgba,p3.rgba,jpegStd.byte_count)!=0&&
   std::memcmp(jpegStd.rgba,adobe.rgba,jpegStd.byte_count)!=0&&
   ar_render_jpeg_color(context,pixels.data(),pixels.size(),128,96,4,&p,nullptr,&badColor)!=0&&!badColor.rgba;
 ar_image_free(&jpegStd);ar_image_free(&jpegAlias);ar_image_free(&p3);ar_image_free(&adobe);
 ar_image_free(&p3Reference);ar_image_free(&adobeReference);ar_image_free(&badColor);
 // Exercise the real physical canvas geometry for every supported format.
 const char* formats[]={"135","135_half","120_645","120_6x6","120_6x7","120_6x8","120_6x9","135_xpan","120_6x12","120_6x17"};
 bool frames=true;
 p.fast=1;p.auto_exposure=0;p.grain=0;p.film_id="fujifilm_velvia_100";
 ARImage baseline{},again{};
 frames=frames&&ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&baseline)==0;
 for(const char* format:formats){
   p.frame_format=format;
   for(bool portrait:{false,true}){
     auto width=portrait?96:128,height=portrait?128:96;
     ARImage edge{};
     auto rc=ar_render(context,pixels.data(),pixels.size(),width,height,&p,nullptr,&edge);
     bool valid=rc==0&&edge.width>=width&&edge.height>=height&&
         (portrait?edge.height>edge.width:edge.width>edge.height)&&edge.byte_count==size_t(edge.width)*edge.height*4u;
     std::printf("physical frame %s %s %dx%d -> %dx%d %s\n",format,portrait?"portrait":"landscape",
         width,height,edge.width,edge.height,valid?"PASS":ar_last_error());
     frames=frames&&valid;
     ar_image_free(&edge);
   }
 }
 // A second film route, real edge fog and leaks, a rejected invalid format,
 // then ordinary-frame bit identity to catch accidental sticky state.
 p.film_id="kodak_portra_400";p.frame_format="135";
 ARImage clean{},leaky{},invalid{};
 frames=frames&&ar_render(context,pixels.data(),pixels.size(),96,128,&p,nullptr,&clean)==0;
 p.frame_fog=1.2f;p.frame_leaks=2.f;
 frames=frames&&ar_render(context,pixels.data(),pixels.size(),96,128,&p,nullptr,&leaky)==0&&
    clean.byte_count==leaky.byte_count&&std::memcmp(clean.rgba,leaky.rgba,clean.byte_count)!=0;
 p.frame_format="bad_format";
 frames=frames&&ar_render(context,pixels.data(),pixels.size(),96,128,&p,nullptr,&invalid)!=0&&!invalid.rgba;
 // A small but extremely slender source would imply a huge film canvas.
 // Reject on the exact plan, before any expensive expanded spectral render.
 std::vector<uint8_t> slender(64*10000*4,255);
 ARImage tooLarge{};
 p.frame_format="120_6x6";
 const auto rejected=ar_render(context,slender.data(),slender.size(),64,10000,&p,nullptr,&tooLarge);
 frames=frames&&rejected==4&&!tooLarge.rgba;
 std::printf("expanded canvas memory gate=%s\n",rejected==4&&!tooLarge.rgba?"PASS":"FAIL");
 ar_image_free(&tooLarge);
 p.frame_format=nullptr;p.film_id="fujifilm_velvia_100";
 frames=frames&&ar_render(context,pixels.data(),pixels.size(),128,96,&p,nullptr,&again)==0&&
    again.byte_count==baseline.byte_count&&std::memcmp(again.rgba,baseline.rgba,again.byte_count)==0;
 ar_image_free(&baseline);ar_image_free(&again);ar_image_free(&clean);ar_image_free(&leaky);ar_image_free(&invalid);
 auto* cancel=ar_cancel_create();ar_cancel_request(cancel);ARImage cancelled{};
 const bool stopped=ar_render(context,pixels.data(),pixels.size(),128,96,&p,cancel,&cancelled)==7&&!cancelled.rgba;
 ar_cancel_destroy(cancel);ar_image_free(&a);ar_image_free(&b);ar_image_free(&c);ar_image_free(&tone);
 ar_image_free(&paper);ar_image_free(&repeat);ar_image_free(&silver);ar_destroy(context);
 std::printf("portable true spectral films=%s cancellation=%s tone/paper/cache=%s silver constraints=%s\n",
 real?"PASS":"FAIL",stopped?"PASS":"FAIL",controls?"PASS":"FAIL",compatible&&incompatible?"PASS":"FAIL");
 return real&&stopped&&controls&&compatible&&incompatible&&frames&&colors?0:1;
}
