// SPDX-License-Identifier: GPL-3.0-only
// A/B both actual embedded SPIR-V geometries on the same real Vulkan ICD.
#include "gpu/halation_workgroup.h"
#include "gpu/vulkan_compute.h"
#include "model/diffusion.h"
#include "model/halation_psf.h"
#include "spektra.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#include <utility>
using spk::gpu::halation_workgroup_y;
static_assert(halation_workgroup_y(256,32,8,1,16384)==8);
static_assert(halation_workgroup_y(128,32,8,1,16384)==4);
static_assert(halation_workgroup_y(256,32,4,1,16384)==4);
static_assert(halation_workgroup_y(127,32,8,1,16384)==0);
static_assert(halation_workgroup_y(256,31,8,1,16384)==0);
static_assert(halation_workgroup_y(256,32,3,1,16384)==0);
static_assert(halation_workgroup_y(256,32,8,0,16384)==0);
static_assert(halation_workgroup_y(256,32,8,1,12287)==0);
static_assert(halation_workgroup_y(128,32,4,1,12288)==4);
namespace {
void ck(bool ok,const char* what){if(!ok){std::fprintf(stderr,"FAIL %s\n",what);std::exit(1);}}
std::vector<double> scene(int w,int h){
 std::vector<double> f(size_t(w)*h*3);
 for(int y=0;y<h;++y)for(int x=0;x<w;++x)for(int c=0;c<3;++c)
   f[(size_t(y)*w+x)*3+c]=.05+.12*double(x+1)/w+.08*double(y+1)/h+.03*c+((x*7+y*13+c*3)%31==0?3.0+.2*c:0.0);
 return f;
}
void write(const std::string& out,const std::string& tag,const void*p,size_t n){std::ofstream f(out+"/"+tag+".bin",std::ios::binary);f.write((const char*)p,n);ck(bool(f),"write exact comparison bytes");}
void cases(const char* outdir,int expected){
 for(const auto wh:{std::pair<int,int>{193,137},{1,57},{57,1},{65,33},{32,32},{7,9}})for(bool signedPsf:{false,true}){
  const int w=wh.first,h=wh.second;const double pitch=9.0;auto raw=scene(w,h);std::vector<double> cpu=raw,gpu(raw.size());
  spk::HalationParams p{};p.active=true;p.scatter_amount=1.;p.scatter_spatial_scale=1.;p.halation_amount=1.;p.halation_spatial_scale=1.;p.halation_n_bounces=3;p.halation_bounce_decay=.5;
  p.halation_renormalize=true;p.back_reflection=signedPsf;p.base_thickness_um=120.;
  const double a[]={2.0,30.0,8.0},b[]={6.0,9.0,12.0},z[]={6.0,60.0,24.0};
  spk::gpu::HalationScatterRequest r{};r.raw_rgb=raw.data();r.width=w;r.height=h;r.pixel_size_um=pitch;r.scatter_amount=p.scatter_amount;r.scatter_spatial_scale=p.scatter_spatial_scale;r.halation_amount=p.halation_amount;r.halation_spatial_scale=p.halation_spatial_scale;r.halation_n_bounces=p.halation_n_bounces;r.halation_bounce_decay=p.halation_bounce_decay;r.halation_renormalize=p.halation_renormalize;
  double sigma[12]{},weight[12]{};
  for(int c=0;c<3;++c){p.scatter_core_um[c]=r.scatter_core_um[c]=a[c];p.scatter_tail_um[c]=r.scatter_tail_um[c]=b[c];p.scatter_tail_weight[c]=r.scatter_tail_weight[c]=.38+.15*c;p.halation_strength[c]=r.halation_strength[c]=signedPsf?spk::kBackReflectionStrength[c]:.18/(c+1);p.halation_first_sigma_um[c]=r.halation_first_sigma_um[c]=z[c];
   for(int k=0;k<4;++k){sigma[k*3+c]=spk::kBackReflectionSigmaOverBase[k][c]*p.base_thickness_um/pitch;weight[k*3+c]=spk::kBackReflectionWeight[k][c];}}
  if(signedPsf){r.halation_psf_count=4;r.halation_psf_sigma_px=sigma;r.halation_psf_weight=weight;}
  spk::apply_halation_um(cpu.data(),w,h,p,pitch);
  const std::string tag=std::to_string(w)+"x"+std::to_string(h)+(signedPsf?"-signed":"-gauss");
  spk::gpu::HalationScatterDiagnostics d{};ck(spk::gpu::halation_scatter(r,gpu.data(),&d)&&d.engaged,"actual GPU engaged");ck(expected ? d.workgroup_invocations==static_cast<uint32_t>(expected) : (d.workgroup_invocations==128||d.workgroup_invocations==256),"actual selected shader geometry");
  double worst=0,sse=0;for(size_t i=0;i<raw.size();++i){ck(std::isfinite(gpu[i]),"finite GPU");const double x=std::abs(std::log10(std::max(0.,cpu[i])+1e-10)-std::log10(std::max(0.,gpu[i])+1e-10));worst=std::max(worst,x);sse+=x*x;}
  const double rms=std::sqrt(sse/raw.size());std::printf("%s actual_group=%u max_abs=%.9g rms=%.9g\n",tag.c_str(),d.workgroup_invocations,worst,rms);ck(worst<=1e-4&&rms<=1e-5,"original GPU/CPU parity bounds");write(outdir,tag,gpu.data(),gpu.size()*8);
  if(w>1&&h>1){auto rb=r;rb.band_bytes_override=uint64_t(std::max(w,h))*12*6;std::vector<double> band(raw.size());spk::gpu::HalationScatterDiagnostics db{};ck(spk::gpu::halation_scatter(rb,band.data(),&db)&&db.engaged&&db.workgroup_invocations==d.workgroup_invocations,"real one-line GPU bands");ck(band==gpu,"whole and bands exact");write(outdir,tag+"-band",band.data(),band.size()*8);}
  auto refused=r;refused.halation_psf_count=0;refused.halation_first_sigma_um[0]=1.e9;std::vector<double> sentinel(raw.size(),-13.);spk::gpu::HalationScatterDiagnostics bad{};
  ck(!spk::gpu::halation_scatter(refused,sentinel.data(),&bad)&&!bad.engaged&&std::all_of(sentinel.begin(),sentinel.end(),[](double v){return v==-13.;}),"unsupported sigma fails closed before touching caller output");
 }
}
void whole_film(const char* assets,const char* outdir){
 const int w=640,h=960;auto raw=scene(w,h);std::vector<float> src(raw.begin(),raw.end());spk_engine* e=nullptr;ck(spk_engine_create(assets,&e)==SPK_OK,"film engine");
 for(const char* stock:{"cinestill_800t","kodak_portra_400"})for(bool band:{false,true}){
   spk_params p{};spk_default_params(&p);p.film_profile=stock;p.print_profile="kodak_2383";p.auto_exposure=0;p.input_cctf_decoding=0;p.output_cctf_encoding=1;p.extended_dynamic_range=1;p.gpu_export=SPK_GPU_EXPORT_CPU_NOISE;p.fast_render=1;p.grain_active=p.glare_active=p.print_glare_active=0;p.disable_buffer_memos=1;p.halation_active=1;p.halation_headroom_ev=4;p.halation_halation_amount=.5f;
   spk_set_band_render_limits(band?1LL:1LL<<40,band?int64_t(w)*500:0LL);if(band)spk_set_whole_frame_pixel_limit(int64_t(w)*h-1);
   const auto g=spk_gpu_halation_frames(),b=spk_band_render_bands();spk_image in{src.data(),w,h,SPK_CS_PROPHOTO},o{};
   ck(spk_simulate_cancellable(e,&in,&p,&o,nullptr,nullptr)==SPK_OK&&o.width==w&&o.height==h,"full actual film frame");spk_set_whole_frame_pixel_limit(0);ck(spk_gpu_halation_frames()>g,"actual film used shader");if(band)ck(spk_band_render_bands()>b,"actual film banded");
   std::printf("film %s %s halation_frames=%llu bands=%llu\n",stock,band?"band":"whole",(unsigned long long)(spk_gpu_halation_frames()-g),(unsigned long long)(spk_band_render_bands()-b));write(outdir,std::string(stock)+(band?"-band":"-whole"),o.data,src.size()*4);spk_image_free(&o);
 }
 spk_engine_destroy(e);
}
}
int main(int argc,char**argv){ck(argc==4,"outdir assets expected_invocations");ck(spk::gpu::available(),"real Vulkan device required");cases(argv[1],std::atoi(argv[3]));whole_film(argv[2],argv[1]);std::puts("test_halation_workgroup: ALL OK");}
