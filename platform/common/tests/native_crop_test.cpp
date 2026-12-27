// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include "spektra.h"
#include "runtime/stages/crop_resize.h"
#include <algorithm>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cmath>
namespace {
struct Image { ARImage v{}; ~Image(){ar_image_free(&v);} };
bool same(const Image& a,const Image& b){return a.v.width==b.v.width&&a.v.height==b.v.height&&a.v.byte_count==b.v.byte_count&&a.v.rgba&&b.v.rgba&&std::memcmp(a.v.rgba,b.v.rgba,a.v.byte_count)==0;}
}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    ARContext* ctx=ar_create(argv[1]);if(!ctx)return 2;
    spk_engine* engine=nullptr;if(spk_engine_create(argv[1],&engine)!=SPK_OK)return 2;
    auto reference=[&](const std::vector<uint8_t>& bytes,int w,int h,const AROptions& crop,Image& out){
        std::vector<float> rgb(w*h*3);
        for(int n=0;n<w*h;n++)for(int c=0;c<3;c++)rgb[3*n+c]=bytes[4*n+c]/255.f;
        spk_image input{rgb.data(),w,h,SPK_CS_SRGB},result{};
        spk_params p{};spk_default_params(&p);p.film_profile="fujifilm_velvia_100";p.print_profile="kodak_2383";
        p.scan_film=1;p.input_cctf_decoding=1;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
        p.fast_render=crop.fast;p.grain_active=crop.grain;p.auto_exposure=crop.auto_exposure;
        p.halation_halation_amount=crop.halation_amount;p.halation_headroom_ev=crop.headroom_ev;p.gpu_export=SPK_GPU_EXPORT_OFF;
        p.crop=crop.crop_active;p.crop_center[0]=crop.crop_center_x;p.crop_center[1]=crop.crop_center_y;
        p.crop_size[0]=crop.crop_size_x;p.crop_size[1]=crop.crop_size_y;
        auto rc=spk_simulate(engine,&input,&p,&result);
        if(rc!=SPK_OK){spk_image_free(&result);return false;}
        size_t n=size_t(result.width)*result.height;auto* rgba=(uint8_t*)std::malloc(n*4);
        if(!rgba){spk_image_free(&result);return false;}
        for(size_t i=0;i<n;i++){for(int c=0;c<3;c++)rgba[4*i+c]=uint8_t(std::lround(std::clamp(result.data[3*i+c],0.f,1.f)*255.f));rgba[4*i+3]=255;}
        out.v={rgba,result.width,result.height,n*4};spk_image_free(&result);return true;
    };
    bool ok=true;
    for(const auto& dims:std::vector<std::pair<int,int>>{{127,95},{95,127}}){
        const int w=dims.first,h=dims.second;
        std::vector<uint8_t> rgba(w*h*4);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            auto* p=rgba.data()+4*(y*w+x);
            p[0]=(x*13+y*3)%256;p[1]=(x*7+y*15)%256;p[2]=(x*19+y*9)%256;p[3]=255;
        }
        AROptions base{};ar_default_options(&base);base.auto_exposure=0;base.grain=0;base.halation_amount=0;
        Image before,after;
        ok=ok&&!ar_render(ctx,rgba.data(),rgba.size(),w,h,&base,nullptr,&before.v);
        for(float extent:{.75f,.35f,.12f}){
            AROptions crop=base;crop.crop_active=1;crop.crop_center_x=.7f;crop.crop_center_y=.35f;
            crop.crop_size_x=extent;crop.crop_size_y=extent*.66f;
            double center[]={crop.crop_center_x,crop.crop_center_y},size[]={crop.crop_size_x,crop.crop_size_y};
            int row,col,ch,cw;
            spk::crop_box(h,w,center,size,&row,&col,&ch,&cw);
            Image actual,oracle,edge;
            bool actualOK=ar_render(ctx,rgba.data(),rgba.size(),w,h,&crop,nullptr,&actual.v)==0;
            bool oracleOK=reference(rgba,w,h,crop,oracle);
            const bool equal=actualOK&&oracleOK&&same(actual,oracle)&&actual.v.width==cw&&actual.v.height==ch;
            crop.frame_format="135";
            bool edgeOK=ar_render(ctx,rgba.data(),rgba.size(),w,h,&crop,nullptr,&edge.v)==0&&edge.v.width>=cw&&edge.v.height>=ch;
            ok=ok&&equal&&edgeOK;
            std::printf("crop %dx%d extent %.2f -> %dx%d (direct-engine exact=%d), framed %dx%d %s\n",
              w,h,extent,actual.v.width,actual.v.height,equal,edge.v.width,edge.v.height,edgeOK?"PASS":ar_last_error());
        }
        ok=ok&&!ar_render(ctx,rgba.data(),rgba.size(),w,h,&base,nullptr,&after.v)&&same(before,after);
        AROptions tiny=base;tiny.crop_active=1;tiny.crop_size_x=.00001f;tiny.crop_size_y=.00001f;
        tiny.crop_center_x=tiny.crop_center_y=.5f;
        Image bad;ok=ok&&ar_render(ctx,rgba.data(),rgba.size(),w,h,&tiny,nullptr,&bad.v)!=0&&!bad.v.rgba;
    }
    // Keep original scene-based AE when the crop omits a bright center.
    int w=160,h=120;std::vector<uint8_t> scene(w*h*4,255);
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        const uint8_t tone=(x>=42&&x<118&&y>=28&&y<92)?230:62;
        for(int c=0;c<3;c++)scene[4*(y*w+x)+c]=tone;
    }
    AROptions opt{};ar_default_options(&opt);opt.crop_active=1;opt.crop_center_x=.12f;opt.crop_center_y=.12f;
    opt.crop_size_x=.2f;opt.crop_size_y=.16f;opt.grain=0;opt.halation_amount=0;
    Image metered;
    ok=ok&&!ar_render(ctx,scene.data(),scene.size(),w,h,&opt,nullptr,&metered.v);
    if(metered.v.rgba){
        std::vector<uint8_t> cropped(metered.v.width*metered.v.height*4,62);
        for(size_t i=3;i<cropped.size();i+=4)cropped[i]=255;
        Image pre;
        opt.crop_active=0;ok=ok&&!ar_render(ctx,cropped.data(),cropped.size(),metered.v.width,metered.v.height,&opt,nullptr,&pre.v)
          &&!same(metered,pre);
        std::printf("uncropped metering differs from premature crop=%d\n",!same(metered,pre));
    }else ok=false;
    spk_engine_destroy(engine);ar_destroy(ctx);std::printf("native crop=%s\n",ok?"PASS":"FAIL");return ok?0:1;
}
