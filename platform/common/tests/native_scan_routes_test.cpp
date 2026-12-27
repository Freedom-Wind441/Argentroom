// SPDX-License-Identifier: GPL-3.0-or-later
// Genuine camera RAW, actual physical/DI/direct scanner engine. Test the
// legacy ABI defaults and actual route/film-rebate geometry independently.
#include "ARBridge.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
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
struct Pixels{int w,h;std::vector<uint8_t> data;bool operator==(const Pixels& x)const{return w==x.w&&h==x.h&&data==x.data;}};
Pixels pixels(const ARImage& v){return {v.width,v.height,{v.rgba,v.rgba+v.byte_count}};}
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    const std::string output=argv[4];
    FD source{open(argv[2],O_RDONLY)};char temp[]="/tmp/ar-route-proof-XXXXXX";
    FD scratch{mkstemp(temp)};require(source.v>=0&&scratch.v>=0,"real RAW file");unlink(temp);
    ARRawOptions raw{};ar_default_raw_options(&raw);
    raw.preview=1;raw.pixel_ceiling=350000;raw.edge_ceiling=600;
    raw.white_balance=3;raw.temperature_k=4200;raw.tint=1.15;
    ARRawInfo desc{};ARLinearRaw* decoded=nullptr;
    require(!ar_decode_raw_fd(source.v,scratch.v,&raw,nullptr,&desc,&decoded)&&desc.processed_bits==16,"actual RAW decode");
    const std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> owner(decoded,ar_linear_raw_destroy);
    const std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),ar_destroy);
    require(bool(context),"spectral engine");
    AROptions base{};ar_default_options(&base);
    require(base.output_route==AR_ROUTE_LEGACY_AUTO&&base.digital_blue_compensation==0,"legacy new fields inert");
    base.film_id="kodak_portra_400";base.print_id="kodak_2383";base.film_ev=.5;
    base.camera_highlights=-15;base.camera_shadows=25;base.halation_amount=.75;base.headroom_ev=3;
    base.auto_exposure=1;base.grain=0;
    auto render=[&](const AROptions& o){Image image;require(!ar_render_linear_raw(context.get(),decoded,&o,nullptr,&image.v),"native optical route");return pixels(image.v);};
    const auto legacy=render(base);
    std::ifstream legacyFile(argv[3],std::ios::binary);
    const std::vector<uint8_t> expectedLegacy((std::istreambuf_iterator<char>(legacyFile)),{});
    require(legacy.data==expectedLegacy,"old native print bytes unchanged");
    auto physical=base;physical.output_route=AR_ROUTE_PRINT;
    require(render(physical)==legacy,"explicit physical route equals old negative default");
    auto scan=base;scan.output_route=AR_ROUTE_DIRECT_SCAN;
    const auto direct=render(scan);
    auto di=base;di.output_route=AR_ROUTE_DI;
    const auto intermediate=render(di);
    require(!(legacy==direct)&&!(legacy==intermediate)&&!(direct==intermediate),"distinct actual print, direct-film scan and DI");
    auto blue=di;blue.digital_blue_compensation=1;
    const auto compensated=render(blue);
    require(!(compensated==intermediate),"real DI blue compensation affects colour-negative result");
    auto silver=di;silver.film_id="kodak_tri_x_400";silver.print_id="ilford_multigrade_iv_rc";
    const auto silverDI=render(silver);
    silver.output_route=AR_ROUTE_DIRECT_SCAN;
    const auto silverScan=render(silver);
    require(!(silverDI==silverScan),"real silver DI and scan distinct");
    auto ignoredPrint=di;ignoredPrint.print_id="kodak_portra_endura";
    require(render(ignoredPrint)==intermediate,"DI uses actual film target printing density, not inactive selected paper");
    auto ignoredScan=scan;ignoredScan.print_id="kodak_portra_endura";
    require(render(ignoredScan)==direct,"direct scan bypasses actual paper");
    auto edr=di;edr.print_extended_range=1;require(render(edr)==intermediate,"EDR dormant during DI");
    edr=scan;edr.print_extended_range=1;require(render(edr)==direct,"EDR dormant during direct scan");
    auto slide=base;slide.film_id="fujifilm_velvia_100";
    const auto autoSlide=render(slide);
    slide.output_route=AR_ROUTE_DIRECT_SCAN;
    require(render(slide)==autoSlide,"old positive default equals explicit direct");
    slide.output_route=AR_ROUTE_PRINT;
    const auto reversalPrint=render(slide);
    require(!(reversalPrint==autoSlide),"legacy positive print is a different real route");
    slide.print_extended_range=1;
    const auto legacyPositiveEDR=render(slide);
    require(!(legacyPositiveEDR==reversalPrint),"explicit legacy positive print uses real paper EDR");
    slide.print_extended_range=0;
    slide.output_route=AR_ROUTE_DI;Image invalid;
    require(ar_render_linear_raw(context.get(),decoded,&slide,nullptr,&invalid.v)!=0&&!invalid.v.rgba,"positive DI rejected rather than mislabelled");
    auto frame=di;frame.frame_format="120_645";frame.frame_fog=.6;frame.frame_leaks=.35;
    const auto diFrame=render(frame);
    auto scanFrame=frame;scanFrame.output_route=AR_ROUTE_DIRECT_SCAN;
    const auto directFrame=render(scanFrame);
    require(diFrame.w==directFrame.w&&diFrame.h==directFrame.h&&!(diFrame==directFrame),"DI uses film scanner geometry with actual distinct pixels");
    require(diFrame.w>intermediate.w&&diFrame.h>intermediate.h,"real film rebate enlarges canvas without cropping");
    frame.frame_format=nullptr;
    require(render(frame)==intermediate,"turning film rebate off recovers exact DI");
    frame=di;frame.frame_format="135";frame.frame_fog=.5;
    frame.crop_active=1;frame.crop_center_x=.5;frame.crop_center_y=.5;frame.crop_size_x=.55;frame.crop_size_y=.4;
    const auto diCropFrame=render(frame);
    scanFrame=frame;scanFrame.output_route=AR_ROUTE_DIRECT_SCAN;
    const auto scanCropFrame=render(scanFrame);
    require(diCropFrame.w==scanCropFrame.w&&diCropFrame.h==scanCropFrame.h&&!(diCropFrame==scanCropFrame),"crop-first DI rebate exact geometry");
    // Independently decode the same real source and use the engine's actual
    // Android-style scan, DI and blue flags, with the same cancellable call.
    require(lseek(source.v,0,SEEK_SET)==0&&ftruncate(scratch.v,0)==0&&lseek(scratch.v,0,SEEK_SET)==0,"rewind original");
    argentroom::DecodeOptions d;d.whiteBalance=argentroom::WhiteBalanceMode::Custom;
    d.temperatureK=4200;d.tint=1.15;d.halfSize=true;d.maxLongEdge=600;
    d.inputScratchFd=scratch.v;d.admittedBytes=raw.admitted_bytes;
    auto linear=argentroom::decodeFromFd(source.v,d);require(linear.ok,"true independent linear RGB");
    spk_engine* eng=nullptr;require(spk_engine_create(argv[1],&eng)==SPK_OK,"direct core");
    const std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> core(eng,spk_engine_destroy);
    spk_image input{linear.rgb.data(),linear.width,linear.height,SPK_CS_PROPHOTO};
    auto oracle=[&](int scanFilm,int digital,int blueComp,bool edge,bool crop,bool silver=false){
        spk_params p{};spk_default_params(&p);
        p.film_profile=silver?"kodak_tri_x_400":"kodak_portra_400";p.print_profile=silver?"ilford_multigrade_iv_rc":"kodak_2383";
        p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
        p.exposure_compensation_ev=.5;p.print_exposure=1;p.fast_render=1;p.grain_active=0;p.auto_exposure=1;
        p.halation_halation_amount=.75;p.halation_headroom_ev=3;p.camera_tone_highlights=-15;p.camera_tone_shadows=25;
        p.gpu_export=SPK_GPU_EXPORT_OFF;p.scan_film=scanFilm;p.digital_intermediate=digital;p.digital_intermediate_blue_compensation=blueComp;
        if(edge){
            p.overscan_active=1;p.overscan_preserve_composition=1;p.overscan_format=crop?"135":"120_645";
            p.overscan_fog=crop?.5f:.6f;p.overscan_leaks=crop?0.f:.35f;
        }
        if(crop){p.crop=1;p.crop_center[0]=.5f;p.crop_center[1]=.5f;p.crop_size[0]=.55f;p.crop_size[1]=.4f;}
        spk_image image{};
        require(spk_simulate_cancellable(eng,&input,&p,&image,[](void*){return 0;},nullptr)==SPK_OK,"actual explicit Android route");
        Pixels result{image.width,image.height,{}};result.data.reserve(size_t(image.width)*image.height*4);
        for(int i=0;i<image.width*image.height;++i){for(int c=0;c<3;++c)result.data.push_back(ar_display::byte(image.data[i*3+c]));result.data.push_back(255);}
        spk_image_free(&image);return result;
    };
    require(oracle(0,0,0,false,false)==legacy,"direct core physical print");
    require(oracle(1,0,0,false,false)==direct,"direct core film scan");
    require(oracle(0,1,0,false,false)==intermediate,"direct core DI");
    require(oracle(0,1,1,false,false)==compensated,"direct core DI blue");
    require(oracle(0,1,0,true,false)==diFrame,"DI geometry/pixels same actual Android flag path");
    require(oracle(0,1,0,true,true)==diCropFrame,"cropped DI physical rebate same actual Android flag path");
    require(oracle(0,1,0,false,false,true)==silverDI,"silver direct core DI");
    require(oracle(1,0,0,false,false,true)==silverScan,"silver direct core scan");
    auto save=[&](const char* name,const Pixels& p){std::ofstream f(output+"/"+name+".rgba",std::ios::binary);f.write(reinterpret_cast<const char*>(p.data.data()),p.data.size());require(bool(f),"save evidence");std::cout<<"PASS "<<name<<" "<<p.w<<"x"<<p.h<<" "<<p.data.size()<<" RGBA bytes\n";};
    save("print",legacy);save("direct-scan",direct);save("digital-intermediate",intermediate);save("di-blue",compensated);
    save("silver-di",silverDI);save("silver-scan",silverScan);
    save("reversal-scan",autoSlide);save("legacy-reversal-print",reversalPrint);save("di-frame",diFrame);save("scan-frame",directFrame);save("di-crop-frame",diCropFrame);
    std::cout<<"PASS actual identical legacy default and independent explicit C++ flags, source unchanged, positive DI rejected\n";
}
