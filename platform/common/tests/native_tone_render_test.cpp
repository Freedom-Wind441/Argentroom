// SPDX-License-Identifier: GPL-3.0-or-later
// Independent same-source comparison against actual Kotlin-composed master
// points passed directly to the real shared physical engine scanning stage.
#include "ARBridge.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
#include "../NativeToneCurveMath.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <unistd.h>
#include <vector>
struct FD{int v;~FD(){if(v>=0)close(v);}};
struct Image{ARImage v{};~Image(){ar_image_free(&v);}};
static uint32_t word(std::istream&s){uint8_t p[4];s.read(reinterpret_cast<char*>(p),4);assert(s);return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
static float real(std::istream&s){uint32_t v=word(s);float x;std::memcpy(&x,&v,4);return x;}
struct Case{float contrast;ar_curve::Channel raw,composed;};
static void readChannel(std::istream&s,ar_curve::Channel& c){
    c.count=int(word(s));assert(c.count>=0&&c.count<=AR_TONE_POINTS);
    for(int i=0;i<c.count;++i)c.points[i]={real(s),real(s)};
}
static std::vector<Case> readCases(const char* path){
    std::ifstream s(path,std::ios::binary);assert(s);assert(word(s)==0x41524356);
    auto n=word(s);std::vector<Case> out(n);
    for(auto& c:out){c.contrast=real(s);readChannel(s,c.raw);readChannel(s,c.composed);for(int i=0;i<256;++i)(void)real(s);}
    assert(s.peek()==EOF);return out;
}
static void set(ARToneCurve& tone,int ch,const ar_curve::Channel& points){
    float x[16]{},y[16]{};for(int i=0;i<points.count;++i){x[i]=points.points[i].x;y[i]=points.points[i].y;}
    assert(ar_tone_curve_set_channel(&tone,ch,x,y,points.count)==0);
}
static void same(const ARImage& a,const ARImage& b){assert(a.width==b.width&&a.height==b.height&&a.byte_count==b.byte_count&&a.byte_count&&std::memcmp(a.rgba,b.rgba,a.byte_count)==0);}
int main(int argc,char**argv){
    if(argc!=5)return 2;
    auto ctx=std::unique_ptr<ARContext,decltype(&ar_destroy)>(ar_create(argv[1]),ar_destroy);assert(ctx);
    spk_engine* eng=nullptr;assert(spk_engine_create(argv[1],&eng)==SPK_OK);
    auto core=std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)>(eng,spk_engine_destroy);
    const auto cases=readCases(argv[4]);assert(cases.size()==4832);
    FD source{open(argv[2],O_RDONLY)};char scratchName[]="/tmp/ar-tone-XXXXXX";FD scratch{mkstemp(scratchName)};
    assert(source.v>=0&&scratch.v>=0&&unlink(scratchName)==0);
    argentroom::DecodeOptions d;d.halfSize=true;d.maxLongEdge=600;d.admittedBytes=1400ull*1024*1024;d.inputScratchFd=scratch.v;
    auto raw=argentroom::decodeFromFd(source.v,d);assert(raw.ok);
    std::ifstream jpgFile(argv[3],std::ios::binary);std::vector<uint8_t> jpg((std::istreambuf_iterator<char>(jpgFile)),{});
    constexpr int jw=504,jh=378;assert(jpg.size()==size_t(jw)*jh*4);
    std::vector<float> managed(size_t(jw)*jh*4);
    float lut[256];for(int i=0;i<256;++i){const double x=i/255.;lut[i]=float(x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4));}
    for(size_t i=0;i<jpg.size()/4;++i){for(int c=0;c<3;++c)managed[4*i+c]=lut[jpg[4*i+c]];assert(jpg[4*i+3]==255);managed[4*i+3]=1.f;}
    assert(ar_pack_linear_romm(managed.data(),managed.size())==0);
    AROptions base{};ar_default_options(&base);base.film_id="kodak_vision3_500t";base.print_id="kodak_2383";
    base.output_route=AR_ROUTE_PRINT;base.film_ev=.4f;base.grain=0;base.fast=1;
    auto oracle=[&](float* rgb,int w,int h,const ARToneCurve& c,const ar_curve::Channel& composed,const ARImage& actual,const char* lane,int idx){
        spk_params p{};spk_default_params(&p);
        p.film_profile=base.film_id;p.print_profile=base.print_id;p.scan_film=0;p.digital_intermediate=0;
        p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
        p.exposure_compensation_ev=base.film_ev;p.print_exposure=1;p.fast_render=1;p.grain_active=0;p.auto_exposure=1;
        p.halation_halation_amount=base.halation_amount;p.halation_headroom_ev=base.headroom_ev;p.gpu_export=SPK_GPU_EXPORT_OFF;
        p.extended_dynamic_range=base.print_extended_range;p.digital_intermediate_blue_compensation=base.digital_blue_compensation;
        p.camera_tone_highlights=base.camera_highlights;p.camera_tone_shadows=base.camera_shadows;p.camera_tone_whites=base.camera_whites;p.camera_tone_blacks=base.camera_blacks;
        p.tone_curve_active=c.active;
        if(c.active){
            p.tone_curve_master_n=composed.count;
            for(int i=0;i<composed.count;++i){p.tone_curve_master_x[i]=composed.points[i].x;p.tone_curve_master_y[i]=composed.points[i].y;}
            for(int ch=1;ch<4;++ch){p.tone_curve_rgb_n[ch-1]=c.count[ch];for(int i=0;i<c.count[ch];++i){
                p.tone_curve_rgb_x[ch-1][i]=c.x[ch][i];p.tone_curve_rgb_y[ch-1][i]=c.y[ch][i];}}
        }
        spk_image in{rgb,w,h,SPK_CS_PROPHOTO},out{};
        const int rc=spk_simulate_cancellable(core.get(),&in,&p,&out,[](void*){return 0;},nullptr);assert(rc==SPK_OK);
        assert(out.width==actual.width&&out.height==actual.height&&actual.byte_count==size_t(out.width)*out.height*4);
        size_t differences=0;int maxdiff=0;
        for(size_t i=0;i<actual.byte_count/4;++i){for(int ch=0;ch<3;++ch){
            const auto expected=ar_display::byte(out.data[3*i+ch]);int diff=std::abs(int(actual.rgba[4*i+ch])-int(expected));
            if(diff){if(!differences)std::cerr<<"first "<<lane<<" case "<<idx<<" pixel "<<i<<":"<<ch<<" expected "<<int(expected)<<" actual "<<int(actual.rgba[4*i+ch])<<"\n";++differences;maxdiff=std::max(maxdiff,diff);}}
            assert(actual.rgba[4*i+3]==255);}
        std::cerr<<lane<<" case "<<idx<<" differences "<<differences<<" max "<<maxdiff<<"\n";
        assert(differences==0);
        spk_image_free(&out);
    };
    auto render=[&](const ARToneCurve& c,Image& r,Image& j){
        AROptions opts=base;opts.tone_curve=c;
        assert(ar_render_linear_romm(ctx.get(),raw.rgb.data(),raw.rgb.size(),raw.width,raw.height,&opts,nullptr,&r.v)==0);
        assert(ar_render_jpeg_srgb(ctx.get(),jpg.data(),jpg.size(),jw,jh,&opts,nullptr,&j.v)==0);
    };
    ARToneCurve identity{};Image r0,j0;render(identity,r0,j0);
    ar_curve::Channel empty{};oracle(raw.rgb.data(),raw.width,raw.height,identity,empty,r0.v,"RAW",-1);oracle(managed.data(),jw,jh,identity,empty,j0.v,"JPEG",-1);
    // 302 contrast values for each actual Android master group.
    const std::array<int,8> chosen{0,100,200,3*302+155,4*302+38,5*302+100,7*302+201,10*302+92};
    int groups=0;size_t comparedBytes=0;
    for(int idx:chosen){
        const auto& c=cases[idx];ARToneCurve state{};state.active=1;state.contrast=c.contrast;set(state,0,c.raw);
        if(groups>=4){set(state,1,cases[4*302].raw);set(state,2,cases[5*302].raw);set(state,3,cases[6*302].raw);}
        assert(ar_tone_curve_validate(&state)==0);
        Image a,j;render(state,a,j);
        oracle(raw.rgb.data(),raw.width,raw.height,state,c.composed,a.v,"RAW",idx);
        oracle(managed.data(),jw,jh,state,c.composed,j.v,"JPEG",idx);
        comparedBytes+=a.v.byte_count+j.v.byte_count;++groups;
        if(idx!=100)assert(std::memcmp(a.v.rgba,r0.v.rgba,a.v.byte_count)!=0);
        auto dormant=state;dormant.active=0;Image r,jr;render(dormant,r,jr);
        same(r.v,r0.v);same(jr.v,j0.v);
        std::printf("actual RAW+managed JPEG group %d contrast %.6g active/direct exact, inactive prior exact\n",idx,c.contrast);
    }
    // Actual typed state validation and graph semantics.
    ARToneCurve invalid{};float x[]={0,.7f,.5f,1},y[]={0,.2f,.8f,1};
    assert(ar_tone_curve_set_channel(&invalid,0,x,y,4)!=0);
    x[1]=.25f;assert(ar_tone_curve_set_channel(&invalid,0,x,y,4)==0);
    invalid.contrast=101;assert(ar_tone_curve_validate(&invalid)!=0);
    invalid.contrast=10;float plot[128]{};
    assert(ar_tone_curve_sample(&invalid,0,1,plot,128)==0&&plot[0]==0&&plot[127]==1);
    invalid.active=1;assert(ar_tone_curve_sample(&invalid,0,1,plot,128)==0);
    assert(ar_tone_curve_sample(&invalid,2,1,plot,128)!=0);
    std::cout<<"PASS actual raw "<<raw.width<<"x"<<raw.height<<", managed JPEG "<<jw<<"x"<<jh<<", "<<groups
             <<" independent original Android master/real shared engine groups, "<<comparedBytes<<" exact RGBA bytes; dormant/default identical, invalid point rejection\n";
}
