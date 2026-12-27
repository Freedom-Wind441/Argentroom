// SPDX-License-Identifier: GPL-3.0-or-later
// Run only with the manifest and genuine CC0 original extracted from the
// Android producer's verified artifact. Expected values are independent.
#include "ARBridge.h"
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <unistd.h>
namespace {
struct FD { int v; ~FD(){ if(v>=0) close(v); } };
int check(const std::string& text, ARCameraProjectInfo& p){
    return ar_camera_project_manifest(reinterpret_cast<const uint8_t*>(text.data()),text.size(),&p);
}
bool near(double a,double b){return std::abs(a-b)<1.e-5;}
}
int main(int argc,char** argv){
    if(argc!=4)return 2;
    std::ifstream file(argv[2],std::ios::binary);
    std::string manifest((std::istreambuf_iterator<char>(file)),{});
    ARCameraProjectInfo p{};
    if(check(manifest,p)!=0 || std::string(p.source_name)!="Argentroom_20240703_094843_456.dng" ||
       p.source_bytes!=10290665 ||std::string(p.source_sha256)!="50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6" ||
       p.recipe_state!=2||p.rotation!=0||!p.is_raw||std::string(p.film_id)!="kodak_portra_400"||
       std::string(p.print_id)!="kodak_2383"||!near(p.film_ev,.5)||!near(p.paper_ev,0)||
       !near(p.shadows,25)||!near(p.highlights,-15)||p.grain||!p.auto_exposure||
       !near(p.halation,.75)||!near(p.headroom,3)||p.raw_white_balance!=3||
       !near(p.raw_temperature,4200)||!near(p.raw_tint,1.15)||
       p.has_unmapped_geometry||p.has_unmapped_masks||p.has_unmapped_stamp)return 3;
    const auto edited=p;
    std::cout<<"PASS actual Android fixture projection: source identity, film, print, all tone, halo, RAW WB\n";
    auto rejected=[&](const char* name,const std::string& a,const std::string& b){
        auto changed=manifest;auto i=changed.find(a);if(i==std::string::npos)return false;
        changed.replace(i,a.size(),b);
        const bool ok=check(changed,p)!=0;
        std::cout<<(ok?"PASS ":"FAIL ")<<name<<'\n';return ok;
    };
    if(!rejected("other schema","org.argentroom.camera-project","org.argentroom.other-project")||
       !rejected("other version","\"version\":1","\"version\":2")||
       !rejected("fractional source length","10290665","10290665.0")||
       !rejected("different source path","Argentroom_20240703","../Argentroom_20240703")||
       !rejected("recipe rotation not right angle","\"rotation\":0","\"rotation\":1")||
       !rejected("duplicate header field","\"rotation\":0","\"rotation\":0,\"rotation\":90")||
       !rejected("incorrect source digest",edited.source_sha256,"no-sha")||
       !rejected("unsupported WB enum","\"whiteBalance\":\"CUSTOM\"","\"whiteBalance\":\"OTHER\""))return 4;
    // Real engine decode/edit: the parsed recipe isn't a dummy UI object.
    ARContext* ctx=ar_create(argv[1]);if(!ctx)return 5;
    FD input{open(argv[3],O_RDONLY)};char temp[]="/tmp/ar-camera-project-XXXXXX";
    FD scratch{mkstemp(temp)};if(input.v<0||scratch.v<0){ar_destroy(ctx);return 6;}unlink(temp);
    ARRawOptions raw{};ar_default_raw_options(&raw);raw.preview=1;raw.pixel_ceiling=350000;
    raw.edge_ceiling=960;raw.white_balance=edited.raw_white_balance;
    raw.temperature_k=edited.raw_temperature;raw.tint=edited.raw_tint;
    ARRawInfo info{};ARLinearRaw* decoded=nullptr;
    if(ar_decode_raw_fd(input.v,scratch.v,&raw,nullptr,&info,&decoded)!=0){std::cerr<<ar_last_error()<<'\n';ar_destroy(ctx);return 7;}
    AROptions options{};ar_default_options(&options);
    options.film_id=edited.film_id;options.print_id=edited.print_id;
    options.film_ev=float(edited.film_ev);options.print_ev=float(edited.paper_ev);
    options.camera_shadows=float(edited.shadows);options.camera_highlights=float(edited.highlights);
    options.camera_whites=float(edited.whites);options.camera_blacks=float(edited.blacks);
    options.halation_amount=float(edited.halation);options.headroom_ev=float(edited.headroom);
    options.grain=edited.grain;options.auto_exposure=edited.auto_exposure;
    ARImage first{},again{},changed{};
    bool ok=!ar_render_linear_raw(ctx,decoded,&options,nullptr,&first)&&
            !ar_render_linear_raw(ctx,decoded,&options,nullptr,&again)&&first.byte_count==again.byte_count&&
            std::memcmp(first.rgba,again.rgba,first.byte_count)==0;
    options.film_ev+=.5f;
    ok=ok&&!ar_render_linear_raw(ctx,decoded,&options,nullptr,&changed)&&
       changed.byte_count==first.byte_count&&std::memcmp(changed.rgba,first.rgba,first.byte_count)!=0&&info.processed_bits==16;
    std::cout<<(ok?"PASS":"FAIL")<<" real DNG decode "<<info.width<<"x"<<info.height<<" "
        <<info.processed_bits<<"-bit, editable "<<first.width<<"x"<<first.height<<" render\n";
    ar_image_free(&first);ar_image_free(&again);ar_image_free(&changed);ar_linear_raw_destroy(decoded);ar_destroy(ctx);
    return ok?0:8;
}
