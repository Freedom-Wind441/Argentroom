// SPDX-License-Identifier: GPL-3.0-only
#include "runtime/stages/crop_resize.h"
#include "runtime/stages/autoexposure.h"
#include "kernels/parallel.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <string>
using namespace spk;
using Clock=std::chrono::steady_clock;
struct Geometry {double center[2], size[2];};
const std::array<const char*,13> methods={"center_weighted","average","median","partial","matrix","multi_zone","highlight_weighted","balanced","center","protect_highlights","protect_shadows","adaptive_matrix","unknown"};
static std::vector<float> real_input(const char* name,int w,int h){
 std::vector<float> v(size_t(w)*h*3);std::ifstream f(name,std::ios::binary);f.read(reinterpret_cast<char*>(v.data()),v.size()*4);
 if(!f||f.peek()!=EOF)std::abort();return v;
}
static std::vector<float> synthetic(int w,int h){std::vector<float> v(size_t(w)*h*3);for(size_t i=0;i<v.size();++i)v[i]=float((i*17)%251)/97.0f-0.04f;v[1]=-0.0f;v[2]=0;return v;}
struct Result{std::vector<double> pixels;int w=0,h=0;double ev=0;};
static Result old(const std::vector<float>& in,int w,int h,const Geometry& geometry,const char* metering,int mode,bool cctf){
 Result r; std::vector<double> src(in.begin(),in.end());AeMethod method=AeMethod::kCenterWeighted;const bool known=ae_method_from_string(metering,&method);
 if(mode==1)r.ev=apply_auto_exposure(src.data(),w,h,AeColorSpace::kProPhotoRGB,cctf,method,known);
 if(mode==2||mode==3){r.ev=mode==2?-1.75:2.25;const auto gain=std::pow(2.0,r.ev);for(auto& x:src)x*=gain;}
 CropResizeParams p{};p.crop=true;std::copy_n(geometry.center,2,p.crop_center);std::copy_n(geometry.size,2,p.crop_size);double pitch=7.9;
 crop_and_rescale(src.data(),w,h,p,&r.pixels,&r.w,&r.h,&pitch);if(pitch!=7.9)std::abort();return r;
}
static Result current(const std::vector<float>& in,int w,int h,const Geometry& g,const char* metering,int mode,bool cctf){
 Result r;AeMethod method=AeMethod::kCenterWeighted;const bool known=ae_method_from_string(metering,&method);
 if(mode==1)r.ev=measure_auto_exposure_ev_f32(in.data(),w,h,AeColorSpace::kProPhotoRGB,cctf,method,known);
 if(mode==2||mode==3)r.ev=mode==2?-1.75:2.25;
 crop_promote_f32(in.data(),w,h,g.center,g.size,mode!=0,std::pow(2.0,r.ev),&r.pixels,&r.w,&r.h);return r;
}
static void exact(const Result& a,const Result& b){if(a.w!=b.w||a.h!=b.h||std::memcmp(&a.ev,&b.ev,8)||a.pixels.size()!=b.pixels.size()||(!a.pixels.empty()&&std::memcmp(a.pixels.data(),b.pixels.data(),a.pixels.size()*8))){
 std::cerr<<"FAIL geometry "<<a.w<<'x'<<a.h<<" vs "<<b.w<<'x'<<b.h<<" EV "<<a.ev<<" / "<<b.ev<<'\n';std::abort();}}
int main(int ac,char**av){
 if(ac!=2&&ac!=3)return 2;
 if(ac==3){auto input=real_input(av[1],3020,4032);Geometry g{{.5,.5},{(3020.0/4032)/3.4,1/3.4}};
 const auto t=Clock::now();auto out=std::string(av[2])=="old"?old(input,3020,4032,g,"adaptive_matrix",1,false):current(input,3020,4032,g,"adaptive_matrix",1,false);
 std::cout<<"ROI preprocess actual 3020x4032→"<<out.w<<'x'<<out.h<<" EV "<<out.ev<<" wall_ms="<<std::chrono::duration<double,std::milli>(Clock::now()-t).count()<<'\n';return 0;}
 int count=0;uint64_t values=0;const std::array<Geometry,5> boxes={{{{.5,.5},{.23,.31}},{{0,.999},{.4,.29}},{{1,0},{.33,.48}},{{.27,.9},{1,1}},{{.5,.5},{.015,.02}}}};
 for(const auto dims:{std::pair<int,int>{257,193},{193,257},{15,1},{1,15}}){auto in=synthetic(dims.first,dims.second);for(const auto&g:boxes){for(const char* m:methods)for(bool cctf:{false,true}){
 auto a=old(in,dims.first,dims.second,g,m,1,cctf);auto b=current(in,dims.first,dims.second,g,m,1,cctf);exact(a,b);++count;values+=a.pixels.size();}
 for(int mode:{0,2,3}){auto a=old(in,dims.first,dims.second,g,"center_weighted",mode,false);auto b=current(in,dims.first,dims.second,g,"center_weighted",mode,false);exact(a,b);++count;values+=a.pixels.size();}}}
 auto real=real_input(av[1],3020,4032);const Geometry g{{.5,.5},{(3020.0/4032)/3.4,1/3.4}};
 for(const char*m:methods){auto a=old(real,3020,4032,g,m,1,false);auto b=current(real,3020,4032,g,m,1,false);exact(a,b);++count;values+=a.pixels.size();std::cout<<"real "<<m<<" EV "<<a.ev<<" crop "<<a.w<<'x'<<a.h<<" exact\n";}
 for(int mode:{0,2,3}){auto a=old(real,3020,4032,g,"center_weighted",mode,false);auto b=current(real,3020,4032,g,"center_weighted",mode,false);exact(a,b);++count;values+=a.pixels.size();}
 std::cout<<count<<" FP64 complete ROI/EV groups byte-identical, "<<values<<" values\n";
}
