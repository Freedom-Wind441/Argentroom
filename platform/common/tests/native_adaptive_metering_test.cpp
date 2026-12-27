// SPDX-License-Identifier: GPL-3.0-or-later
#include "spektra.h"
#include "runtime/stages/autoexposure.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>
void ck(bool v,const char* what){if(!v) throw std::runtime_error(what);}
double get(spk_engine* e,const spk_image& in,const spk_params& p){
 double ev=999;ck(spk_meter_exposure_ev(e,&in,&p,&ev)==SPK_OK,"meter failed");ck(std::isfinite(ev),"finite");return ev;
}
std::vector<float> render(spk_engine* e,const spk_image& in,spk_params p,bool preview){
 spk_image out{};
 ck((preview?spk_simulate_preview(e,&in,&p,&out):spk_simulate(e,&in,&p,&out))==SPK_OK,"render");
 std::vector<float> rgb(out.data,out.data+size_t(out.width)*out.height*3);spk_image_free(&out);return rgb;
}
spk_params init(){
 spk_params p;spk_default_params(&p);p.film_profile="fujifilm_velvia_100";p.scan_film=1;
 p.grain_active=0;p.halation_active=0;p.dir_couplers_active=0;p.glare_active=0;
 p.scanner_unsharp[0]=0;p.scanner_unsharp[1]=0;p.scanner_lens_blur=0;
 p.lens_blur_um=0;p.preview_max_size=113;p.gpu_preview=0;p.gpu_export=0;
 p.auto_exposure=1;p.output_color_space=SPK_CS_SRGB;
 return p;
}
void input(std::vector<float>& rgb,int w,int h,int pattern){
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){
  float q=.10f;
  if(pattern==0)q=.184f;
  if(pattern==1)q=(x>w*.39&&x<w*.61&&y>h*.27&&y<h*.58)?2.0f:.065f;
  if(pattern==2)q=x>=w*.82?1.2f:.09f;
  if(pattern==3)q=(x%21==0&&y%11==0)?4.0f:.025f;
  if(pattern==4)q=.76f;
  if(pattern==5)q=0.0f;
  if(pattern==6)q=.03f+.7f*float((x*193+y*17)%997)/998.f;
  size_t i=(size_t(y)*w+x)*3;rgb[i]=rgb[i+1]=rgb[i+2]=q;
 }
}
int main(int argc,char**argv){
 if(argc<2)return 2;
 spk_engine* e=nullptr;ck(spk_engine_create(argv[1],&e)==SPK_OK,"engine");
 const int w=321,h=247;
 std::vector<float> rgb(size_t(w)*h*3);
 spk_image in{rgb.data(),w,h,SPK_CS_PROPHOTO};
 spk_params p=init();
 for(int pat=0;pat<=6;pat++){
  input(rgb,w,h,pat);
  for(const char* method:{"center_weighted","matrix","balanced","adaptive_matrix"}){
   p.auto_exposure_method=method;
   double ev=get(e,in,p);
   std::printf("synthetic %d %s %.9f\n",pat,method,ev);
  }
  p.auto_exposure_method="adaptive_matrix";
  double ev=get(e,in,p);
  if(pat==0)ck(std::abs(ev)<1e-6,"midgray");
  if(pat==5)ck(ev==0.0,"black");
  if(pat==1){p.auto_exposure_method="center_weighted";ck(ev>get(e,in,p)+1.0,"backlight robust");}
  if(pat==6){
   for(float& v:rgb)v*=2.f;
   p.auto_exposure_method="adaptive_matrix";ck(std::abs(get(e,in,p)-(ev-1.0))<1e-5,"scale covariance");
  }
 }
 input(rgb,w,h,1);
 p.auto_exposure_method="adaptive_matrix";double measured=get(e,in,p);
 auto whole=render(e,in,p,false);
 auto prev=render(e,in,p,true);
 p.auto_exposure_locked=1;p.auto_exposure_lock_ev=static_cast<float>(measured);
 ck(get(e,in,p)==measured,"fixed same EV");
 ck(whole==render(e,in,p,false),"whole fixed parity");
 ck(prev==render(e,in,p,true),"preview fixed parity after resize");
 // Source rotation/crop changes never re-meter an explicit anchor.
 p.crop=1;p.crop_center[0]=.5f;p.crop_center[1]=.5f;p.crop_size[0]=.5f;p.crop_size[1]=.35f;
 ck(get(e,in,p)==measured,"crop retains fixed EV");
 auto crop=render(e,in,p,false);ck(!crop.empty(),"actual crop");
 std::vector<float> rot(rgb.size());
 for(int y=0;y<h;y++)for(int x=0;x<w;x++)for(int c=0;c<3;c++)
  rot[(size_t(x)*h+(h-1-y))*3+c]=rgb[(size_t(y)*w+x)*3+c];
 spk_image ri{rot.data(),h,w,SPK_CS_PROPHOTO};
 ck(get(e,ri,p)==measured,"rotation retains fixed EV");
 p.crop=0;
 p.disable_buffer_memos=1; const auto before=spk_band_render_bands();
 spk_set_band_render_limits(1,int64_t(w)*80);
 auto bandFixed=render(e,in,p,false);
 ck(spk_band_render_bands()>before,"actual band path exercised");
 p.auto_exposure_locked=0;p.auto_exposure_lock_ev=0;
 auto bandLive=render(e,in,p,false);
 ck(bandFixed==bandLive,"band fixed/live parity");
 std::printf("render exact parity whole %zu floats preview %zu band %zu; actual bands %llu\n",
   whole.size(),prev.size(),bandFixed.size(),(unsigned long long)(spk_band_render_bands()-before));
 spk_set_band_render_limits(0,0);
 p.auto_exposure_locked=1;p.auto_exposure_lock_ev=std::numeric_limits<float>::quiet_NaN();
 double invalid=0;ck(spk_meter_exposure_ev(e,&in,&p,&invalid)==SPK_ERR_BAD_ARGS,"nonfinite lock reject");
 p.auto_exposure_method="spot_point";
 ck(spk_meter_exposure_ev(e,&in,&p,&invalid)==SPK_ERR_BAD_ARGS,"nonfinite spot reject");
 p.auto_exposure_locked=0;p.auto_exposure_lock_ev=0;
 ck(spk_meter_exposure_ev(e,&in,&p,&invalid)==SPK_ERR_BAD_ARGS,"unbound spot reject");
 p.auto_exposure_locked=1;p.auto_exposure_lock_ev=1.25f;
 ck(get(e,in,p)==1.25,"spot measured EV");
 auto spot=render(e,in,p,false);ck(!spot.empty(),"spot render");
 p.auto_exposure_method="center_weighted";
 ck(spk_meter_exposure_ev(e,&in,&p,&invalid)==SPK_ERR_BAD_ARGS,"stale lock reject");
 p.auto_exposure_locked=0;p.auto_exposure_lock_ev=0;
 // Actual full-resolution scene-linear native LibRaw evidence produced from
 // public Google HDR+ sample DNGs. Never use embedded JPEG for these rows.
 if(argc>=3)for(const auto n:{"indoor","scene"}){
  int rw=std::strcmp(n,"indoor")==0?3036:4048,rh=std::strcmp(n,"indoor")==0?4048:3036;
  std::vector<float> native(size_t(rw)*rh*3);
  std::ifstream f(std::string(argv[2])+"/"+n+".f32",std::ios::binary);
  f.read((char*)native.data(),native.size()*sizeof(float));ck(f.gcount()==std::streamsize(native.size()*sizeof(float)),"fixture bytes");
  spk_image raw{native.data(),rw,rh,SPK_CS_PROPHOTO};
  for(const char* method:{"center_weighted","matrix","balanced","adaptive_matrix"}){
   p.auto_exposure_method=method;
   auto t=std::chrono::steady_clock::now();const double ev=get(e,raw,p);
   auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
   std::printf("real %s %dx%d %s EV %.9f time %.2f ms\n",n,rw,rh,method,ev,ms);
  }
 }
 spk_engine_destroy(e);puts("PASS complete meter contract");
}
