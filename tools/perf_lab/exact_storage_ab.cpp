/* Argentroom — deterministic exact-storage A/B fixture generator. GPL-3.0-or-later. */
#include "spektra.h"
#include "profiles/profile.h"
#include "profiles/json_min.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using Clock=std::chrono::steady_clock;
static size_t n=0; static int bad=0;
static void capture(spk_engine* e,const std::filesystem::path& out,std::string label,spk_image& in,spk_params& p) {
    spk_image result{};auto t=Clock::now();auto status=spk_simulate(e,&in,&p,&result);
    double dt=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
    bool ok=status==SPK_OK && result.data && result.width>=1 && result.height>=1;
    if(ok){
       size_t count=static_cast<size_t>(result.width)*result.height*3;
       for(size_t i=0;i<count;++i)if(!std::isfinite(result.data[i])){ok=false;break;}
       std::ofstream f(out/(label+".bin"),std::ios::binary);
       f.write(reinterpret_cast<const char*>(result.data),count*sizeof(float));
       if(!f)ok=false;
    }
    std::printf("%s status=%d ok=%d %dx%d bands=%llu ms=%.3f\n",label.c_str(),status,ok,result.width,result.height,(unsigned long long)spk_band_render_bands(),dt);
    ++n;if(!ok)++bad;spk_image_free(&result);
}
int main(int argc,char** argv){
 if(argc!=3)return 2;std::filesystem::path assets=argv[1],out=argv[2];std::filesystem::create_directories(out);
 spk_engine* e=nullptr;if(spk_engine_create(argv[1],&e)!=SPK_OK)return 2;
 std::vector<std::filesystem::path> files;for(auto&p:std::filesystem::directory_iterator(assets/"profiles"))if(p.path().extension()==".json")files.push_back(p.path());
 std::sort(files.begin(),files.end());
 constexpr int W=48,H=31;std::vector<float> pix(W*H*3);
 for(int y=0;y<H;++y)for(int x=0;x<W;++x){
   size_t i=3*(y*W+x);unsigned a=static_cast<unsigned>(x+2*y+1);
   pix[i]=float((a*139)%7331+32)/4096.f;pix[i+1]=float((a*97+13)%5251+16)/4096.f;pix[i+2]=float((a*61+77)%4123+42)/4096.f;
   if((x-12)*(x-12)+(y-10)*(y-10)<7){pix[i]=12.f;pix[i+1]=8.f;pix[i+2]=5.f;}
 }
 spk_image in{pix.data(),W,H,SPK_CS_LINEAR_SRGB};
 for(auto f:files){
    auto id=f.stem().string();std::ifstream s(f);std::string t((std::istreambuf_iterator<char>(s)),{});auto root=spk::json::parse(t);
    if(root->at("info").at("stage").str!="filming")continue;
    auto stock=spk::load_profile_string(t);spk_params p{};spk_default_params(&p);p.film_profile=id.c_str();p.print_profile=stock.is_positive()?"kodak_2383":stock.target_print.c_str();p.scan_film=stock.is_positive();
    p.grain_active=p.auto_exposure=p.glare_active=p.print_glare_active=0;p.halation_active=0;p.scanner_unsharp[1]=p.scanner_lens_blur=0;
    for(int fast=0;fast<2;++fast){p.fast_render=fast;capture(e,out,id+"-route-"+std::to_string(fast),in,p);}
 }
 for(auto id:{"kodak_portra_400","fujifilm_velvia_100","cinestill_800t","ilford_hp5_plus_400"}){
   auto stock=spk::load_profile_file((assets/"profiles"/(std::string(id)+".json")).string());
   for(int mode=0;mode<8;++mode){
    if(stock.is_positive()&&(mode==4||mode==5))continue;
    spk_params p{};spk_default_params(&p);p.film_profile=id;p.print_profile=stock.is_positive()?"kodak_2383":stock.target_print.c_str();p.scan_film=stock.is_positive();
    p.auto_exposure=p.grain_active=p.glare_active=p.print_glare_active=0;
    p.scanner_unsharp[1]=p.scanner_lens_blur=0;
    p.halation_active=(mode>=6);p.halation_headroom_ev=(mode>=6)?4.f:0.f;
    if(mode==1)p.spectral_gaussian_blur=.7f;
    if(mode==2)p.apply_hanatos_surface=1;
    if(mode==3){p.camera_filter_uv[0]=1.f;p.camera_filter_uv[1]=390.f;p.camera_filter_uv[2]=8.f;p.camera_filter_ir[0]=1.f;p.camera_filter_ir[1]=705.f;p.camera_filter_ir[2]=12.f;p.camera_filter="w8";}
    if(mode==4||mode==5){p.digital_intermediate=mode-3;p.digital_intermediate_blue_compensation=1;}
    if(mode==7){p.overscan_active=1;spk_set_band_render_limits(1,512);}
    for(int fast=0;fast<2;++fast){p.fast_render=fast;capture(e,out,std::string(id)+"-mode-"+std::to_string(mode)+"-"+std::to_string(fast),in,p);}
    if(mode==7)spk_set_band_render_limits(0,0);
   }
 }
 spk_engine_destroy(e);std::printf("cases=%zu invalid=%d\n",n,bad);return bad?1:0;
}
