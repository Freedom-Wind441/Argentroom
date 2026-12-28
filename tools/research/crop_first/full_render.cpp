// SPDX-License-Identifier: GPL-3.0-only
#include "spektra.h"
#include "runtime/memory_budget.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>
using Clock=std::chrono::steady_clock;
using Engine=std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)>;
static Engine create(const char*a){spk_engine* e=nullptr;if(spk_engine_create(a,&e)!=SPK_OK)std::abort();return Engine(e,spk_engine_destroy);}
static std::vector<float> source(const char* f,int&w,int&h,bool tile){w=3020;h=4032;std::vector<float> v(size_t(w)*h*3);
 std::ifstream in(f,std::ios::binary);in.read(reinterpret_cast<char*>(v.data()),v.size()*4);if(!in||in.peek()!=EOF)std::abort();
 if(tile){const int nw=w*2,nh=h*2;std::vector<float> dst(size_t(nw)*nh*3);for(int y=0;y<nh;++y){const auto* row=v.data()+size_t(y%h)*w*3;auto* d=dst.data()+size_t(y)*nw*3;std::copy_n(row,size_t(w)*3,d);std::copy_n(row,size_t(w)*3,d+size_t(w)*3);}w=nw;h=nh;v.swap(dst);}
 return v;}
static spk_params params(const char* method,int route,int w,int h,float zoom,bool spatial,bool preview=false){spk_params p{};spk_default_params(&p);p.scan_film=route;
 p.film_profile=route?"fujifilm_velvia_100":"kodak_portra_400";p.print_profile="kodak_portra_endura";p.auto_exposure_method=method;
 p.crop=1;p.crop_center[0]=.5f;p.crop_center[1]=.5f;const float longest=std::max(w,h);p.crop_size[0]=float(w)/longest/zoom;p.crop_size[1]=float(h)/longest/zoom;
 p.gpu_preview=p.gpu_export=0;p.disable_buffer_memos=preview?0:1;p.preview_max_size=1536;
 if(!spatial){p.grain_active=p.halation_active=p.glare_active=p.print_glare_active=0;p.dir_diffusion_size_um=p.lens_blur_um=p.scanner_lens_blur=p.scanner_unsharp[1]=0;}
 else{p.film_profile=route?"kodak_vision3_500t":"cinestill_800t";p.grain_active=1;p.halation_active=1;p.grain_amount=.3f;p.halation_halation_amount=.6f;}
 return p;}
static std::vector<float> render(spk_engine* e,spk_image in,const spk_params& p,bool preview,const std::string& output,const char* name){spk_image out{};auto t=Clock::now();
 const auto bands_before=spk_band_render_bands();
 const auto status=preview?spk_simulate_preview_cancellable(e,&in,&p,&out,nullptr,nullptr):spk_simulate_cancellable(e,&in,&p,&out,nullptr,nullptr);
 if(status!=SPK_OK||!out.data){std::cerr<<name<<" status "<<spk_status_str(status)<<'\n';std::abort();}
 const auto bands=spk_band_render_bands()-bands_before;
 if((std::string(name)=="forced-band")!=(bands>0)){std::cerr<<name<<" unexpected band count "<<bands<<'\n';std::abort();}
 auto n=size_t(out.width)*out.height*3;std::vector<float> pixels(out.data,out.data+n);
 std::cout<<name<<" "<<out.width<<'x'<<out.height<<" bytes="<<n*4<<" bands="<<bands<<" ms="<<std::chrono::duration<double,std::milli>(Clock::now()-t).count()<<'\n';
 if(output!="-"){std::ofstream f(output+"-"+name+".f32",std::ios::binary);f.write(reinterpret_cast<const char*>(out.data),n*4);if(!f)std::abort();}
 spk_image_free(&out);return pixels;}
int main(int ac,char**av){if(ac!=5)return 2;const std::string mode=av[3];const std::string output=av[4];auto& budget=spk::memory::process_memory_budget();budget.set_limit_bytes(UINT64_MAX);
 spk_set_band_render_limits(std::numeric_limits<int64_t>::max()/4,4'000'000);spk_set_whole_frame_pixel_limit(0);int w,h;
 if(mode=="real"||mode=="tiled"){
  auto v=source(av[2],w,h,mode=="tiled");spk_image in{v.data(),w,h,SPK_CS_PROPHOTO};auto e=create(av[1]);auto p=params("adaptive_matrix",1,w,h,3.4f,false);p.auto_exposure_locked=1;p.auto_exposure_lock_ev=-.342644f;
  render(e.get(),in,p,false,output,"print-ceiling");return 0;
 }
 auto v=source(av[2],w,h,false);spk_image in{v.data(),w,h,SPK_CS_PROPHOTO};
 for(int route:{0,1}){
  auto e=create(av[1]);auto p=params("center_weighted",route,w,h,3.4f,false);render(e.get(),in,p,false,output,route?"real-slide":"real-print");
  p=params("adaptive_matrix",route,w,h,3.4f,false,true);auto first=render(e.get(),in,p,true,output,route?"preview-slide":"preview-print");
  auto warm=render(e.get(),in,p,true,output,route?"warm-slide":"warm-print");if(first.size()!=warm.size()||std::memcmp(first.data(),warm.data(),first.size()*4))std::abort();
  p.output_color_space=SPK_CS_ADOBE_RGB;render(e.get(),in,p,true,output,route?"warm-slide-adobe":"warm-print-adobe");
 }
 // Verify the full decoded input was never edited in place by any route.
 {std::ifstream f(av[2],std::ios::binary);std::vector<float> row(size_t(w)*3);
  for(int y=0;y<h;++y){f.read(reinterpret_cast<char*>(row.data()),row.size()*4);
    if(!f||std::memcmp(row.data(),v.data()+size_t(y)*w*3,row.size()*4))std::abort();}
  if(f.peek()!=EOF)std::abort();}
 v.clear();v.shrink_to_fit();w=321;h=237;v.resize(size_t(w)*h*3);for(size_t i=0;i<v.size();++i)v[i]=float((i*29+17)%251)/153.0f;
 in={v.data(),w,h,SPK_CS_PROPHOTO};auto e=create(av[1]);
 auto p=params("balanced",0,w,h,1.8f,true);p.crop_center[0]=.97f;p.crop_center[1]=.03f;p.contrast_mask_active=1;p.contrast_mask_highlights=.6f;p.contrast_mask_shadows=.4f;
 render(e.get(),in,p,false,output,"spatial-grain-print");
 p=params("protect_highlights",1,w,h,2.2f,true);p.crop_center[0]=.03f;p.crop_center[1]=.97f;render(e.get(),in,p,false,output,"spatial-grain-scan");
 p=params("spot_point",0,w,h,1.4f,false);p.auto_exposure_locked=1;p.auto_exposure_lock_ev=.7f;p.input_cctf_decoding=1;render(e.get(),in,p,false,output,"locked-spot-encoded");
 p=params("median",1,w,h,1.0f,false);p.crop_size[0]=1;p.crop_size[1]=1;p.auto_exposure=0;render(e.get(),in,p,false,output,"full-box");
 p=params("matrix",0,w,h,2.0f,false);p.upscale_factor=1.25f;render(e.get(),in,p,false,output,"rescale-unchanged");
 // Exact cancellation at an actual poll, followed by a separate result with same recipe.
 p=params("average",1,w,h,1.5f,false);spk_image cancelled{};int polls=0;
 const auto stop=[](void* state)->int{return ++*static_cast<int*>(state)>=3;};
 const auto s=spk_simulate_cancellable(e.get(),&in,&p,&cancelled,stop,&polls);
 if(s!=SPK_ERR_CANCELLED||cancelled.data)std::abort();spk_image_free(&cancelled);
 render(e.get(),in,p,false,output,"after-cancel");
 p=params("center_weighted",0,w,h,1.0f,false);p.crop=0;render(e.get(),in,p,false,output,"no-crop");
 p.disable_buffer_memos=0;render(e.get(),in,p,true,output,"no-crop-preview");
 // Exercise unchanged forced-band case separately, with a known safe plan.
 spk_set_band_render_limits(1,20'000);p=params("center_weighted",1,w,h,1.1f,false);
 render(e.get(),in,p,false,output,"forced-band");
 for(size_t i=0;i<v.size();++i)if(v[i]!=float((i*29+17)%251)/153.0f)std::abort();
}
