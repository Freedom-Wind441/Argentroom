// SPDX-License-Identifier: GPL-3.0-or-later
// Actual complete production engine; candidate and historical reference link
// the identical test against identical common stages, not a model of a slider.
#include "spektra.h"
#include "kernels/unpack_srgb.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {
void check(bool ok,const char* why){if(!ok){std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1);}}
struct Scene{std::string name;int w,h;std::vector<float> data;};
Scene synth(const char* name,int w=384,int h=256){
 Scene s{name,w,h,std::vector<float>(size_t(w)*h*3)};
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){
    const double dx=double(x)/w-.50,dy=double(y)/h-.50;
    float v=.003f;
    if(s.name=="night")v=dx*dx+dy*dy<.0036?1.f:.003f;
    else if(s.name=="day")v=x>=w/2?.98f:.18f+.03f*float(y)/h;
    else if(s.name=="nonclip")v=x>=w/2?.60f:.18f+.03f*float(y)/h;
    else if(s.name=="uniform")v=.55f;
    else if(s.name=="band")v=(std::hypot(dx,dy)<.075||std::hypot(dx+.21,dy-.19)<.055)?1.5f:.12f+.08f*float(y)/h;
    float* p=&s.data[(size_t(y)*w+x)*3];p[0]=p[1]=p[2]=v;
 }
 return s;
}
Scene photo(const char* path){
 int w=768,h=512;std::vector<uint8_t> rgba(size_t(w)*h*4);std::ifstream in(path,std::ios::binary);
 check(bool(in.read(reinterpret_cast<char*>(rgba.data()),rgba.size())),"actual photo input");
 Scene s{"photo",w,h,std::vector<float>(size_t(w)*h*3)};
 std::array<float,2304> terms{};
 constexpr float m[]={.5290825f,.3303437f,.1405738f,.0982640f,.8734031f,.0283329f,.0167029f,.1176946f,.8656026f};
 for(int i=0;i<256;++i){const float c=i/255.f,l=c<=.04045f?c/12.92f:float(std::pow((c+.055)/1.055,2.4));
   for(int k=0;k<3;++k)for(int j=0;j<3;++j)terms[(k*256+i)*3+j]=m[j*3+k]*l;}
 check(spk::unpack_srgb_band(rgba.data(),w*4,w,h,0,h,terms.data(),s.data.data(),s.data.size()),"photo ingress");
 return s;
}
void render(spk_engine* e,const Scene& s,const std::string& name,const char* outdir,
            int fast,bool gpu,float ev,float amount,float radius,bool band=false,const char* film="cinestill_800t"){
 spk_params p{};spk_default_params(&p);
 p.film_profile=film;p.print_profile="kodak_2383";p.auto_exposure=0;
 p.input_cctf_decoding=0;p.extended_dynamic_range=1;p.output_cctf_encoding=1;p.output_color_space=SPK_CS_SRGB;
 p.gpu_export=gpu?SPK_GPU_EXPORT_CPU_NOISE:SPK_GPU_EXPORT_OFF;p.gpu_preview=0;p.disable_buffer_memos=1;
 p.grain_active=p.glare_active=p.print_glare_active=0;p.halation_active=1;
 p.halation_headroom_ev=ev;p.halation_halation_amount=amount;p.halation_halation_spatial_scale=radius;p.fast_render=fast;
 spk_set_band_render_limits(band?1LL:1LL<<40,band?int64_t(s.w)*400:0LL);
 if(band)spk_set_whole_frame_pixel_limit(int64_t(s.w)*s.h-1);
 const auto b0=spk_band_render_bands();const auto g0=spk_gpu_halation_frames();
 spk_image in{const_cast<float*>(s.data.data()),s.w,s.h,SPK_CS_PROPHOTO},out{};
 check(spk_simulate_cancellable(e,&in,&p,&out,nullptr,nullptr)==SPK_OK,"render status");
 spk_set_whole_frame_pixel_limit(0);
 check(out.width==s.w&&out.height==s.h&&out.data,"full output size");
 if(band)check(spk_band_render_bands()>b0,"actual banding must engage");
 for(size_t i=0;i<s.data.size();++i)check(std::isfinite(out.data[i]),"nonfinite output");
 const std::string path=std::string(outdir)+"/"+name+".f32";
 std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(out.data),s.data.size()*sizeof(float));check(bool(file),"write result");
 int x=s.w/2,y=s.h/2;const float* q=out.data+(size_t(y)*s.w+x)*3;
 std::printf("%s,%d,%d,%d,%.7f,%.7f,%.7f,%.7g,%.7g,%.7g,%llu,%llu\n",name.c_str(),s.w,s.h,fast,ev,amount,radius,q[0],q[1],q[2],(unsigned long long)(spk_band_render_bands()-b0),(unsigned long long)(spk_gpu_halation_frames()-g0));
 std::fflush(stdout);spk_image_free(&out);
}
}
int main(int argc,char** argv){
 check(argc==4||argc==5,"assets outdir gpu [licensed photo.rgba]");
 const bool gpu=std::atoi(argv[3])!=0;const auto initialGpu=spk_gpu_halation_frames();
 spk_engine* e=nullptr;check(spk_engine_create(argv[1],&e)==SPK_OK,"engine");
 std::vector<Scene> scenes;for(const char* n:{"night","day","nonclip","uniform"})scenes.push_back(synth(n));
 if(argc==5)scenes.push_back(photo(argv[4]));
 std::puts("case,width,height,fast,requested_ev,amount,radius,core_r,core_g,core_b,bands,gpu_halations");
 for(const auto& s:scenes)for(int fast:{0,1}){
    const std::string k=s.name+"-f"+std::to_string(fast)+"-";
    auto run=[&](const char* tag,float ev,float a,float r,const char* film="cinestill_800t"){
       render(e,s,k+tag,argv[2],fast,gpu,ev,a,r,false,film);};
    run("off",4,0,1);run("micro",4,.000001f,1);run("low",4,.01f,1);
    run("half-old",1,.125f,1);run("half",4,.125f,1);run("quarter",4,.25f,1);
    run("normal0",0,1,1);run("normal4",4,1,1);run("normal8",8,1,1);
    run("radius0-ev0",0,1,0);run("radius0-ev4",4,1,0);
    run("radius-micro",4,1,.000001f);run("radius-low",4,1,.01f);
    run("radius-half-old",1,1,.125f);run("radius-half",4,1,.125f);
    run("other-stock",4,.01f,1,"kodak_portra_400");
 }
 const auto band=synth("band",640,960);
 for(int fast:{0,1}){
    const std::string k="band-f"+std::to_string(fast)+"-";
    render(e,band,k+"half-old",argv[2],fast,gpu,1,.125f,1,true);
    render(e,band,k+"half",argv[2],fast,gpu,4,.125f,1,true);
    render(e,band,k+"normal4",argv[2],fast,gpu,4,1,1,true);
 }
 if(gpu)check(spk_gpu_halation_frames()>initialGpu,"Vulkan route actually engaged");
 std::printf("actual Vulkan halation frames=%llu\n",(unsigned long long)(spk_gpu_halation_frames()-initialGpu));
 spk_engine_destroy(e);
}
