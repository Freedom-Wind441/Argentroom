// Camera source geometry regression: preserve actual upright image samples
// through the physical rebate and allocate real detail for a cropped preview.
#include "spektra.h"
#include "model/overscan.h"
#include "model/film_reference.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <memory>
#include <cstring>

namespace {
struct Output : spk_image { Output() : spk_image{} {} ~Output(){spk_image_free(this);} };
bool valid(const Output& o) {
    if(!o.data||o.width<=0||o.height<=0)return false;
    for(size_t i=0;i<size_t(o.width)*o.height*3;++i)if(!std::isfinite(o.data[i]))return false;
    return true;
}
}
int main(int argc,char**argv){
 if(argc!=2)return 2;
 const std::string root=argv[1];
 const auto film=spk::load_profile_file(root+"/profiles/cinestill_800t.json");
 const auto paper=spk::load_profile_file(root+"/profiles/kodak_2383.json");
 spk_params p{};spk_default_params(&p);
 p.overscan_active=1;p.overscan_preserve_composition=1;
 p.date_imprint_active=1;p.date_imprint_text="26 12 27";p.date_imprint_data_text="F1.8 1/120 ISO 100";
 int layouts=0,masks=0;
 for(const char* fmt:{"135","135_half","120_645","120_6x6","120_6x7","120_6x8","120_6x9","135_xpan","120_6x12","120_6x17"}) {
  p.overscan_format=fmt;
  for(const char* mode:{"strip","filed"}) {
   p.overscan_mode=mode;
   for(const auto wh:{std::pair<int,int>{120,160},{160,120},{143,147},{147,143},{100,100},{83,199},{199,83}}) {
    int w=wh.first,h=wh.second;spk::OverscanPlan plan;std::string error;
    if(!spk::prepare_overscan(p,film,paper,spk::kTungstenFilmIlluminant,w,h,76,plan,error)){
        std::fprintf(stderr,"layout failed %s: %s\n",fmt,error.c_str());return 3;
    }
    const auto& l=plan.layout;
    if(l.frame_w!=unsigned(w)||l.frame_h!=unsigned(h)||l.canvas_w<unsigned(w)||l.canvas_h<unsigned(h)||
       (w<h&&l.canvas_w>=l.canvas_h)||(w>h&&l.canvas_w<=l.canvas_h)||l.scan_rot!=0.0||
       std::fabs(l.A[0]*l.A[3]-l.A[1]*l.A[2]-1.0)>1e-12){
        std::fprintf(stderr,"fit %s %s %dx%d -> content %ux%u canvas %ux%u\n",fmt,mode,w,h,l.frame_w,l.frame_h,l.canvas_w,l.canvas_h);return 4;
    }
    spk::prepare_overscan_masks(plan);
    for(const auto& m:plan.masks) {
      if(m.width<=0||m.height<=0||m.x<0||m.y<0||
         m.x+m.width>int(l.canvas_w)||m.y+m.height>int(l.canvas_h)) return 5;
      ++masks;
    }
    ++layouts;
   }
  }
 }
 // Compatibility: an explicit fixed 135 gate on 4:3 really crops.
 p.overscan_preserve_composition=0;p.overscan_format="135";
 int w=120,h=160;spk::overscan_crop(p,w,h);
 if(w>=120||h!=160)return 6;
 spk_engine* raw=nullptr;
 if(spk_engine_create(argv[1],&raw)!=SPK_OK)return 7;
 std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> engine(raw,spk_engine_destroy);
 int rendered=0,previewCases=0;
 for(auto wh:{std::pair<int,int>{306,408},{408,306}}){
  const int iw=wh.first,ih=wh.second;
  std::vector<float> rgb(size_t(iw)*ih*3);
  for(size_t i=0;i<rgb.size();++i) rgb[i]=.10f+float((i*193)%997)/1031.f;
  spk_image in{rgb.data(),iw,ih,SPK_CS_PROPHOTO};
  for(float zoom:{1.f,2.f,3.4f}){
   spk_params q{};spk_default_params(&q);
   q.film_profile="fujifilm_velvia_100";q.scan_film=1;
   q.grain_active=q.halation_active=q.auto_exposure=q.glare_active=0;
   q.scanner_unsharp[1]=q.scanner_lens_blur=0;
   q.crop=zoom>1;
   q.crop_size[0]=float(iw)/std::max(iw,ih)/zoom;
   q.crop_size[1]=float(ih)/std::max(iw,ih)/zoom;
   q.crop_center[0]=q.crop_center[1]=.5f;
   q.preview_max_size=96;
   Output preview;
   if(spk_simulate_preview(engine.get(),&in,&q,&preview)!=SPK_OK||!valid(preview)||
      std::abs(std::max(preview.width,preview.height)-96)>2||
      (iw<ih)!=(preview.width<preview.height)){
       std::fprintf(stderr,"crop preview %.1f %dx%d actual %dx%d\n",zoom,iw,ih,preview.width,preview.height);return 8;
   }
   ++previewCases;
   // Actual camera save with physical edge on the post-crop linear source:
   // output follows the original orientation and remains larger than the
   // visible photo. No input mutation or double crop.
   q.overscan_active=1;q.overscan_preserve_composition=1;q.overscan_format="135";
   q.fast_render=1;q.disable_buffer_memos=1;
   Output result;
   const std::vector<float> before=rgb;
   if(spk_simulate(engine.get(),&in,&q,&result)!=SPK_OK||!valid(result)||
      (iw<ih)!=(result.width<result.height)||
      std::max(result.width,result.height)<std::lround(std::max(iw,ih)/zoom)||
      std::memcmp(rgb.data(),before.data(),rgb.size()*sizeof(float))!=0){
      std::fprintf(stderr,"crop render %.1f %dx%d actual %dx%d\n",zoom,iw,ih,result.width,result.height);return 9;
   }
   ++rendered;
  }
 }
 std::printf("fit layouts=%d imprint masks=%d fixed gate legacy crop=PASS crop previews=%d actual framed renders=%d source unchanged=PASS\n",layouts,masks,previewCases,rendered);
 return 0;
}
