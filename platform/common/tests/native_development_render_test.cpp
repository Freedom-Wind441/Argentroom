// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
#include "../NativeDevelopment.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <tuple>
#include <unistd.h>
#include <vector>
struct FD{int value;~FD(){if(value>=0)close(value);}};
struct Image{ARImage v{};~Image(){ar_image_free(&v);}};
struct Case{std::string film,paper,ef,ep;int route,f,p,storedF,storedP;float exposure,y,m,c;int db;};
static std::vector<Case> cases(const char* path){
    std::ifstream in(path);assert(in);std::vector<Case> out;Case v;
    while(in>>v.film>>v.paper>>v.route>>v.f>>v.p>>v.storedF>>v.storedP>>v.ef>>v.ep>>v.exposure>>v.y>>v.m>>v.c>>v.db)out.push_back(v);
    assert(in.eof()&&out.size()==252);return out;
}
static std::vector<uint8_t> bytes(const ARImage& a){return {a.rgba,a.rgba+a.byte_count};}
static void compare(const ARImage& actual,const spk_image& expected,const Case& c,const char* lane){
    assert(actual.width==expected.width&&actual.height==expected.height&&actual.byte_count==size_t(expected.width)*expected.height*4);
    size_t delta=0;int biggest=0;
    for(size_t i=0;i<actual.byte_count/4;++i){for(int ch=0;ch<3;++ch){
        const int diff=std::abs(int(actual.rgba[i*4+ch])-int(ar_display::byte(expected.data[i*3+ch])));
        delta+=diff!=0;biggest=std::max(diff,biggest);
    }assert(actual.rgba[i*4+3]==255);}
    if(delta)std::cerr<<"mismatch "<<lane<<" "<<c.film<<" "<<c.paper<<" "<<c.route<<" "<<c.f<<" "<<c.p<<" "<<delta<<" max "<<biggest<<"\n";
    assert(delta==0);
}
int main(int argc,char**argv){
    if(argc!=5)return 2;
    auto rows=cases(argv[4]);
    for(const auto& c:rows){
        assert(ar_development_stored(0,c.f)==c.storedF&&ar_development_stored(1,c.p)==c.storedP);
        assert(ar_development::asset(0,c.film,c.f)==c.ef&&ar_development::asset(1,c.paper,c.p)==c.ep);
    }
    assert(ar_development_time_at(0,2)==390&&ar_development_time_at(1,2)==300&&ar_development_time_at(1,5)<0);
    assert(ar_development_stored(0,241)<0&&ar_development_stored(1,-1)<0&&!ar_development_supported(0,"kodak_double_x_5222"));
    std::cout<<"252 actual Android canonical time/asset pairs exact"<<std::endl;
    auto ctx=std::unique_ptr<ARContext,decltype(&ar_destroy)>(ar_create(argv[1]),ar_destroy);assert(ctx);
    spk_engine* e=nullptr;assert(spk_engine_create(argv[1],&e)==0);auto core=std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)>(e,spk_engine_destroy);
    FD source{open(argv[2],O_RDONLY)};char scratchName[]="/tmp/ar-development-XXXXXX";FD scratch{mkstemp(scratchName)};
    assert(source.value>=0&&scratch.value>=0&&unlink(scratchName)==0);
    argentroom::DecodeOptions d;d.halfSize=true;d.maxLongEdge=480;d.admittedBytes=1400ull*1024*1024;d.inputScratchFd=scratch.value;
    auto raw=argentroom::decodeFromFd(source.value,d);assert(raw.ok);
    std::ifstream jpgFile(argv[3],std::ios::binary);std::vector<uint8_t> jpg((std::istreambuf_iterator<char>(jpgFile)),{});
    constexpr int jw=504,jh=378;assert(jpg.size()==size_t(jw)*jh*4);
    std::vector<float> managed(size_t(jw)*jh*4);float lut[256];
    for(int i=0;i<256;++i){double x=i/255.;lut[i]=float(x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4));}
    for(size_t i=0;i<jpg.size()/4;++i){for(int k=0;k<3;++k)managed[4*i+k]=lut[jpg[4*i+k]];assert(jpg[4*i+3]==255);managed[4*i+3]=1.f;}
    assert(ar_pack_linear_romm(managed.data(),managed.size())==0);
    size_t compared=0;std::set<std::vector<uint8_t>> rawPrimary,jpegPrimary;
    std::map<std::tuple<std::string,std::string,int,int,int>,std::vector<uint8_t>> seen;
    auto test=[&](const Case& c,bool jpeg){
        AROptions opts{};ar_default_options(&opts);opts.film_id=c.film.c_str();opts.print_id=c.paper.c_str();opts.output_route=c.route;
        opts.film_development_seconds=c.f;opts.print_development_seconds=c.p;opts.film_ev=.4f;opts.grain=0;
        Image actual;
        int rc=jpeg?ar_render_jpeg_srgb(ctx.get(),jpg.data(),jpg.size(),jw,jh,&opts,nullptr,&actual.v):
          ar_render_linear_romm(ctx.get(),raw.rgb.data(),raw.rgb.size(),raw.width,raw.height,&opts,nullptr,&actual.v);
        assert(rc==0);
        spk_params p{};spk_default_params(&p);p.film_profile=c.ef.c_str();p.print_profile=c.ep.c_str();
        p.scan_film=c.route==AR_ROUTE_DIRECT_SCAN;p.digital_intermediate=c.route==AR_ROUTE_DI;
        p.exposure_compensation_ev=.4f;p.print_exposure=c.exposure;
        p.y_filter_neutral=c.y;p.m_filter_neutral=c.m;p.c_filter_neutral=c.c;p.neutral_print_filters_from_database=c.db;
        p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;p.extended_dynamic_range=0;
        p.halation_halation_amount=opts.halation_amount;p.halation_headroom_ev=opts.headroom_ev;p.fast_render=1;p.grain_active=0;p.auto_exposure=1;
        p.camera_tone_highlights=opts.camera_highlights;p.camera_tone_shadows=opts.camera_shadows;p.camera_tone_whites=opts.camera_whites;p.camera_tone_blacks=opts.camera_blacks;
        p.digital_intermediate_blue_compensation=0;p.gpu_export=SPK_GPU_EXPORT_OFF;
        spk_image in{jpeg?managed.data():raw.rgb.data(),jpeg?jw:raw.width,jpeg?jh:raw.height,SPK_CS_PROPHOTO},out{};
        assert(spk_simulate_cancellable(core.get(),&in,&p,&out,[](void*){return 0;},nullptr)==0);
        compare(actual.v,out,c,jpeg?"JPEG":"RAW");spk_image_free(&out);compared+=actual.v.byte_count;
        return bytes(actual.v);
    };
    for(const auto& c:rows){
        const bool primary=c.film=="lab_double_x"&&c.paper=="lab_print_2302"&&c.route==AR_ROUTE_PRINT;
        // 25 independent measured pair combinations. The explicit centre
        // time is also compared against the legacy zero encoding.
        if(primary){
            if(c.f==0||c.p==0)continue;
            rawPrimary.insert(test(c,false));jpegPrimary.insert(test(c,true));
            continue;
        }
        if(!((c.f==0||c.f==240||c.f==720)&&(c.p==0||c.p==120||c.p==540)))continue;
        auto result=test(c,false);
        // Semantic inactive timers must not alter otherwise identical
        // images, including a remembered print time under direct scan/DI.
        const int ef=c.film=="lab_double_x"?c.storedF:0;
        const int ep=c.route==AR_ROUTE_PRINT&&c.paper=="lab_print_2302"?c.storedP:0;
        auto key=std::make_tuple(c.film,c.paper,c.route,ef,ep);
        auto it=seen.find(key);if(it!=seen.end())assert(result==it->second);else seen.emplace(std::move(key),std::move(result));
    }
    // Native historic defaults and the explicitly selected centre remain
    // exactly the canonical physical asset, no hidden timing conversion.
    auto a=rows.front(),b=a;b.f=390;b.p=300;assert(test(a,false)==test(b,false));assert(test(a,true)==test(b,true));
    assert(rawPrimary.size()==25&&jpegPrimary.size()==25);
    AROptions invalid{};ar_default_options(&invalid);invalid.film_development_seconds=241;Image rejected;
    assert(ar_render_jpeg_srgb(ctx.get(),jpg.data(),jpg.size(),jw,jh,&invalid,nullptr,&rejected.v)!=0&&rejected.v.rgba==nullptr);
    std::cout<<"PASS real RAW "<<raw.width<<"x"<<raw.height<<" and managed JPEG "<<jw<<"x"<<jh<<": "<<compared<<" RGBA bytes exact to actual Android asset/grade oracle; "
      <<rawPrimary.size()<<"/25 distinct RAW and "<<jpegPrimary.size()<<"/25 distinct JPEG process pairs; dormant/center/default exact, invalid rejected\n";
}
