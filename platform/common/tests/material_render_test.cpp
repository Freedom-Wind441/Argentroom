// SPDX-License-Identifier: GPL-3.0-or-later
// Real Android-exported DNG, real portable bridge; independent grade-2
// explicit print filtration matches the ordinary silver pair.
#include "ARBridge.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>
namespace {
void require(bool ok,const char* where){if(!ok){std::cerr<<where<<": "<<ar_last_error()<<'\n';std::exit(1);}}
struct FD{int v;~FD(){if(v>=0)close(v);}};
struct Image{ARImage v{};~Image(){ar_image_free(&v);}};
ARCameraProjectInfo read(const std::string& path){
    std::ifstream f(path,std::ios::binary);const std::string s((std::istreambuf_iterator<char>(f)),{});
    ARCameraProjectInfo info{};
    require(!ar_camera_project_manifest(reinterpret_cast<const uint8_t*>(s.data()),s.size(),&info),"project projection");
    return info;
}
AROptions options(const ARCameraProjectInfo& p){
    AROptions o{};ar_default_options(&o);
    o.film_id=p.film_id;o.print_id=p.print_id;
    o.film_ev=float(p.film_ev);o.print_ev=float(p.paper_ev);
    o.camera_highlights=float(p.highlights);o.camera_shadows=float(p.shadows);
    o.camera_whites=float(p.whites);o.camera_blacks=float(p.blacks);
    o.auto_exposure=p.auto_exposure;o.grain=p.grain;
    o.halation_amount=float(p.halation);o.headroom_ev=float(p.headroom);
    o.frame_format=p.frame_format;o.frame_fog=float(p.frame_fog);o.frame_leaks=float(p.frame_leaks);
    return o;
}
std::vector<uint8_t> bytes(const ARImage& v){return {v.rgba,v.rgba+v.byte_count};}
}
int main(int argc,char** argv){
    if(argc!=4)return 2;
    const std::string root=argv[2];
    FD source{open(argv[3],O_RDONLY)};char tmp[]="/tmp/ar-material-proof-XXXXXX";
    FD scratch{mkstemp(tmp)};require(source.v>=0&&scratch.v>=0,"actual source fd");unlink(tmp);
    ARRawOptions decode{};ar_default_raw_options(&decode);
    decode.preview=1;decode.pixel_ceiling=350000;decode.edge_ceiling=600;
    decode.white_balance=3;decode.temperature_k=4200;decode.tint=1.15;
    ARRawInfo desc{};ARLinearRaw* raw=nullptr;
    require(!ar_decode_raw_fd(source.v,scratch.v,&decode,nullptr,&desc,&raw)&&desc.processed_bits==16,"actual RAW decode");
    const std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> owned(raw,ar_linear_raw_destroy);
    const std::unique_ptr<ARContext,decltype(&ar_destroy)> ctx(ar_create(argv[1]),ar_destroy);
    require(bool(ctx),"create actual engine");
    struct Example{const char* file,*film,*paper;bool frame;};
    const Example examples[]={
        {"parent","kodak_portra_400","kodak_2383",false},
        {"slide","fujifilm_velvia_100","kodak_2383",false},
        {"negative","kodak_vision3_500t","fujifilm_crystal_archive_typeii",false},
        {"silver","kodak_tri_x_400","ilford_multigrade_iv_rc",false},
        {"paper","kodak_portra_400","kodak_portra_endura",false},
        {"frame","kodak_portra_400","kodak_2383",true},
        {"frameoff","kodak_portra_400","kodak_2383",false},
        {"slide-to-negative","kodak_portra_400","kodak_portra_endura",false},
        {"lc-exit","fujifilm_velvia_100","kodak_2383",false}};
    std::map<std::string,std::vector<uint8_t>> rendered;
    for(const auto& e:examples){
        auto info=read(root+"/"+e.file+".json");
        require(std::string(info.film_id)==e.film&&std::string(info.print_id)==e.paper,"stock identity");
        require(info.is_raw&&info.raw_white_balance==3&&info.raw_temperature==4200&&std::abs(info.raw_tint-1.15f)<1.e-5,"original input calibration");
        auto actual=options(info);
        AROptions independent{};ar_default_options(&independent);
        independent.film_id=e.film;independent.print_id=e.paper;
        independent.film_ev=.5;independent.camera_highlights=-15;independent.camera_shadows=25;
        independent.halation_amount=.75;independent.headroom_ev=3;independent.auto_exposure=1;independent.grain=0;
        if(e.frame){independent.frame_format="120_645";independent.frame_fog=.6;independent.frame_leaks=.35;}
        Image img,expected;
        require(!ar_render_linear_raw(ctx.get(),raw,&actual,nullptr,&img.v),"edited real render");
        require(!ar_render_linear_raw(ctx.get(),raw,&independent,nullptr,&expected.v),"independent explicit route render");
        require(img.v.width==expected.v.width&&img.v.height==expected.v.height&&bytes(img.v)==bytes(expected.v),"explicit route pixel parity");
        rendered.emplace(e.file,bytes(img.v));
        std::ofstream output(root+"/"+e.file+".rgba",std::ios::binary);
        output.write(reinterpret_cast<const char*>(img.v.rgba),img.v.byte_count);require(bool(output),"save real render evidence");
        std::cout<<"PASS "<<e.file<<" "<<img.v.width<<"x"<<img.v.height<<" "<<img.v.byte_count<<" RGBA bytes\n";
    }
    require(rendered.at("parent")==rendered.at("frameoff"),"turning border off restores original image");
    require(rendered.at("paper")==rendered.at("slide-to-negative"),"return to identical paper restores same material output");
    require(rendered.at("slide")==rendered.at("lc-exit"),"plain film route has no LC look");
    for(auto name:{"slide","negative","silver","paper","frame"})
        require(rendered.at("parent")!=rendered.at(name),"each real distinct stock/paper or frame changes output");

    // Independently decode the same source through LibRaw and drive the
    // actual shared engine using Android's grade 2 explicit neutral Y=68,
    // M=C=0. No assumption that all silver/color pairs use the same table.
    require(lseek(source.v,0,SEEK_SET)==0&&ftruncate(scratch.v,0)==0&&lseek(scratch.v,0,SEEK_SET)==0,"reset actual source");
    argentroom::DecodeOptions d;
    d.whiteBalance=argentroom::WhiteBalanceMode::Custom;
    d.temperatureK=4200;d.tint=1.15;d.halfSize=true;d.maxLongEdge=600;
    d.inputScratchFd=scratch.v;d.admittedBytes=decode.admitted_bytes;
    auto linear=argentroom::decodeFromFd(source.v,d);
    require(linear.ok&&linear.width*linear.height<=decode.pixel_ceiling&&std::max(linear.width,linear.height)<=600,"independent linear RGB");
    spk_engine* engine=nullptr;require(spk_engine_create(argv[1],&engine)==SPK_OK,"direct engine");
    const std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> direct(engine,spk_engine_destroy);
    spk_image input{linear.rgb.data(),linear.width,linear.height,SPK_CS_PROPHOTO},out{};
    spk_params p{};spk_default_params(&p);
    p.film_profile="kodak_tri_x_400";p.print_profile="ilford_multigrade_iv_rc";
    p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
    p.exposure_compensation_ev=.5;p.print_exposure=1;p.fast_render=1;p.grain_active=0;p.auto_exposure=1;
    p.halation_halation_amount=.75;p.halation_headroom_ev=3;p.camera_tone_highlights=-15;p.camera_tone_shadows=25;
    p.gpu_export=SPK_GPU_EXPORT_OFF;
    auto paint=[&](const spk_params& options){
        require(spk_simulate_cancellable(engine,&input,&options,&out,[](void*){return 0;},nullptr)==SPK_OK,"direct true spectral render");
        std::vector<uint8_t> rgba;rgba.reserve(size_t(out.width)*out.height*4);
        for(int i=0;i<out.width*out.height;++i){
            for(int c=0;c<3;++c)rgba.push_back(ar_display::byte(out.data[i*3+c]));
            rgba.push_back(255);
        }
        spk_image_free(&out);return rgba;
    };
    const auto db=paint(p);
    p.neutral_print_filters_from_database=0;p.c_filter_neutral=0;p.m_filter_neutral=0;p.y_filter_neutral=68;
    const auto manual=paint(p);
    p.grain_sublayers_active=0;
    const auto manualSilver=paint(p);
    auto differences=[](const auto& a,const auto& b){
        size_t changed=0;int maximum=0;
        if(a.size()!=b.size())return std::pair<size_t,int>{std::max(a.size(),b.size()),256};
        for(size_t i=0;i<a.size();++i)if(a[i]!=b[i]){++changed;maximum=std::max(maximum,std::abs(int(a[i])-int(b[i])));}
        return std::pair<size_t,int>{changed,maximum};
    };
    auto ab=differences(db,manual),bc=differences(manual,manualSilver),bd=differences(rendered.at("silver"),db);
    std::cout<<"SILVER_RAW_GEOMETRY "<<linear.width<<"x"<<linear.height<<" bridge_RGBA="<<rendered.at("silver").size()<<" direct_RGBA="<<db.size()<<std::endl;
    std::cout<<"SILVER_DIFF database_vs_explicit="<<ab.first<<" max="<<ab.second
        <<" inactive_sublayers="<<bc.first<<" max="<<bc.second<<" bridge_vs_database="<<bd.first<<" max="<<bd.second<<std::endl;
    require(db==manual&&manual==manualSilver,"actual raw standard silver grade equals explicit Android grade 2 filtration");
    const std::unique_ptr<ARContext,decltype(&ar_destroy)> fresh(ar_create(argv[1]),ar_destroy);
    const auto silverInfo=read(root+"/silver.json");
    const auto freshOptions=options(silverInfo);
    Image freshImage;require(!ar_render_linear_raw(fresh.get(),raw,&freshOptions,nullptr,&freshImage.v),"fresh bridge silver render");
    auto rebuilt=bytes(freshImage.v);auto freshDiff=differences(rebuilt,db),warmDiff=differences(rebuilt,rendered.at("silver"));
    std::cout<<"SILVER_FRESH fresh_vs_direct="<<freshDiff.first<<" max="<<freshDiff.second
        <<" fresh_vs_warm="<<warmDiff.first<<" max="<<warmDiff.second<<std::endl;
    require(db==rendered.at("silver"),"direct source decode and bridge identical standard silver grade");
    std::cout<<"PASS true shared spectral engine: actual RAW silver neutral filter table equals explicit Android grade-2 route, "<<db.size()<<" bytes\n";
}
