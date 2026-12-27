// SPDX-License-Identifier: GPL-3.0-or-later
// Actual CC0 DNG optical print highlight expansion; legacy native default
// remains byte-identical. EDR is a paper model, not display HDR.
#include "ARBridge.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <unistd.h>
#include <vector>
namespace {
void require(bool ok,const char* text){if(!ok){std::cerr<<text<<": "<<ar_last_error()<<'\n';std::exit(1);}}
struct FD{int v;~FD(){if(v>=0)close(v);}};
struct Image{ARImage v{};~Image(){ar_image_free(&v);}};
std::vector<uint8_t> rgba(const ARImage& v){return {v.rgba,v.rgba+v.byte_count};}
std::pair<size_t,int> difference(const std::vector<uint8_t>& a,const std::vector<uint8_t>& b) {
    require(a.size()==b.size(),"EDR must preserve actual geometry");
    size_t changed=0;int peak=0;
    for(size_t i=0;i<a.size();++i)if(a[i]!=b[i]){++changed;peak=std::max(peak,std::abs(int(a[i])-int(b[i])));}
    return {changed,peak};
}
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    const std::string output=argv[4];
    FD source{open(argv[2],O_RDONLY)};char scratchName[]="/tmp/ar-edr-proof-XXXXXX";
    FD scratch{mkstemp(scratchName)};require(source.v>=0&&scratch.v>=0,"genuine source fd");unlink(scratchName);
    ARRawOptions raw{};ar_default_raw_options(&raw);
    raw.preview=1;raw.pixel_ceiling=350000;raw.edge_ceiling=600;
    raw.white_balance=3;raw.temperature_k=4200;raw.tint=1.15;
    ARRawInfo desc{};ARLinearRaw* decoded=nullptr;
    require(!ar_decode_raw_fd(source.v,scratch.v,&raw,nullptr,&desc,&decoded)&&desc.processed_bits==16,"genuine source raw");
    const std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> owner(decoded,ar_linear_raw_destroy);
    const std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),ar_destroy);
    require(bool(context),"shared spectral engine");
    AROptions opts{};ar_default_options(&opts);
    require(opts.print_extended_range==0,"legacy native default remains off");
    opts.film_id="kodak_portra_400";opts.print_id="kodak_2383";opts.film_ev=.5;
    opts.camera_highlights=-15;opts.camera_shadows=25;opts.halation_amount=.75;opts.headroom_ev=3;
    opts.auto_exposure=1;opts.grain=0;
    auto render=[&](const AROptions& o){
        Image image;require(!ar_render_linear_raw(context.get(),decoded,&o,nullptr,&image.v),"actual native render");
        return rgba(image.v);
    };
    auto old=render(opts);
    std::ifstream legacyFile(argv[3],std::ios::binary);
    const std::vector<uint8_t> legacy((std::istreambuf_iterator<char>(legacyFile)),{});
    require(old==legacy,"actual pre-EDR native baseline bytes");
    auto on=opts;on.print_extended_range=1;
    auto actual=render(on);
    const auto diff=difference(old,actual);
    require(diff.first>0,"real colour print EDR must affect actual pixels");
    require(render(opts)==old&&render(on)==actual,"switch EDR on/off must return exact prior state");
    for(auto [film,paper]:std::vector<std::pair<const char*,const char*>>{
        {"fujifilm_velvia_100","kodak_2383"},{"kodak_tri_x_400","ilford_multigrade_iv_rc"}}){
        auto bypass=opts;bypass.film_id=film;bypass.print_id=paper;
        auto disabled=render(bypass);bypass.print_extended_range=1;
        require(render(bypass)==disabled,"reversal or silver print bypasses highlight expansion");
    }
    auto invalid=opts;invalid.print_extended_range=2;Image rejected;
    require(ar_render_linear_raw(context.get(),decoded,&invalid,nullptr,&rejected.v)!=0&&!rejected.v.rgba,"invalid EDR flag");
    // Independent actual scene-linear RAW decode and same product cancellable
    // C++ entry, with Android's explicit paper highlight expansion flag.
    require(lseek(source.v,0,SEEK_SET)==0&&ftruncate(scratch.v,0)==0&&lseek(scratch.v,0,SEEK_SET)==0,"reset original");
    argentroom::DecodeOptions d;d.whiteBalance=argentroom::WhiteBalanceMode::Custom;
    d.temperatureK=4200;d.tint=1.15;d.halfSize=true;d.maxLongEdge=600;
    d.inputScratchFd=scratch.v;d.admittedBytes=raw.admitted_bytes;
    auto linear=argentroom::decodeFromFd(source.v,d);require(linear.ok,"independent actual linear input");
    spk_engine* eng=nullptr;require(spk_engine_create(argv[1],&eng)==SPK_OK,"direct engine");
    const std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> direct(eng,spk_engine_destroy);
    spk_image input{linear.rgb.data(),linear.width,linear.height,SPK_CS_PROPHOTO};
    spk_params p{};spk_default_params(&p);
    p.film_profile="kodak_portra_400";p.print_profile="kodak_2383";
    p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
    p.exposure_compensation_ev=.5;p.print_exposure=1;p.fast_render=1;p.grain_active=0;p.auto_exposure=1;
    p.halation_halation_amount=.75;p.halation_headroom_ev=3;p.camera_tone_highlights=-15;p.camera_tone_shadows=25;
    p.gpu_export=SPK_GPU_EXPORT_OFF;
    auto independent=[&](int edr){
        p.extended_dynamic_range=edr;spk_image image{};
        require(spk_simulate_cancellable(eng,&input,&p,&image,[](void*){return 0;},nullptr)==SPK_OK,"explicit physical print");
        require(image.width==linear.width&&image.height==linear.height,"explicit dimensions");
        std::vector<uint8_t> bytes;bytes.reserve(size_t(image.width)*image.height*4);
        for(int i=0;i<image.width*image.height;++i){for(int c=0;c<3;++c)bytes.push_back(ar_display::byte(image.data[i*3+c]));bytes.push_back(255);}
        spk_image_free(&image);return bytes;
    };
    require(independent(0)==old&&independent(1)==actual,"actual Android EDR flag mapped precisely on common input");
    auto save=[&](const char* name,const auto& content){std::ofstream file(output+"/"+name,std::ios::binary);file.write(reinterpret_cast<const char*>(content.data()),content.size());require(bool(file),"save actual evidence");};
    save("edr-off.rgba",old);save("edr-on.rgba",actual);
    std::cout<<"PASS real "<<linear.width<<"x"<<linear.height<<" processed "<<desc.processed_bits<<" bits, "
      <<diff.first<<"/"<<actual.size()<<" changed byte codes, max "<<diff.second<<"\n";
    std::cout<<"PASS legacy baseline exact, explicit same-source Android optical flag exact, both toggles reversible, positive and silver bypass exact\n";
}
