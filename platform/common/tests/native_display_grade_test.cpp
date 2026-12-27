// SPDX-License-Identifier: GPL-3.0-or-later
// Actual independent Android grade oracle can consume the emitted *same*
// ungraded FP32 frame. A second test compares actual native integrated
// rendering with that same expected optical source, before display coding.
#include "ARBridge.h"
#include "CreativeGradeParallel.h"
#include "raw_decoder.h"
#include "spektra.h"
#include <array>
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
template<typename T> void save(const std::string& path,const std::vector<T>& v){
    std::ofstream f(path,std::ios::binary);
    f.write(reinterpret_cast<const char*>(v.data()),v.size()*sizeof(T));require(bool(f),"evidence output");
}
struct Case {const char* name;float saturation,vibrance,gamut;};
constexpr Case cases[]={
    {"neutral",0,0,0},{"monochrome",-100,0,0},{"sat-30",-30,0,0},
    {"sat100",100,0,0},{"vib-70",0,-70,0},{"vib65",0,65,0},
    {"gamut40",0,0,40},{"gamut100",0,0,100},{"mixed",28,-19,53},
    {"mixed-extreme",100,100,100},{"muted",-45,32,18}
};
std::vector<uint8_t> packed(const std::vector<float>& f,const ar_grade::Controls& grade){
    std::vector<uint8_t> result(f.size()/3*4);
    for(size_t i=0;i<f.size()/3;++i){
        float rgb[3]={f[3*i],f[3*i+1],f[3*i+2]};grade.apply(rgb);
        for(size_t c=0;c<3;++c)result[4*i+c]=ar_display::byte(rgb[c]);
        result[4*i+3]=255;
    }
    return result;
}
}
int main(int argc,char** argv){
    if(argc!=5)return 2;
    const std::string D=argv[4];
    // Same exact sampled FP32 inputs, including threshold-adjacent,
    // neutral, clipped, and channel excursions outside [0,1].
    std::vector<float> synthetic;
    for(float x:{-0.15f,0.f,.00001f,.0031308f,.04045f,.0404501f,.18f,.46f,.99999f,1.f,1.35f})
      for(float y:{-.01f,0.f,.02f,.04045f,.46f,1.f,1.2f})
        for(float z:{0.f,.04f,.4f,.85f,1.f})synthetic.insert(synthetic.end(),{x,y,z});
    uint32_t rng=0x7194b3e1u;
    for(int i=0;i<32768*3;++i){rng=rng*1664525u+1013904223u;synthetic.push_back(float(rng>>8)/16777215.f);}
    save(D+"/synthetic.f32",synthetic);
    for(const auto& c:cases){
        ar_grade::Controls grade(c.saturation,c.vibrance,c.gamut);
        std::vector<float> result=synthetic;
        for(size_t i=0;i<result.size();i+=3){
            float rgb[3]={result[i],result[i+1],result[i+2]};grade.apply(rgb);
            for(int j=0;j<3;++j)result[i+j]=rgb[j];
        }
        save(D+"/synthetic-"+c.name+".f32",result);
        auto ref=packed(synthetic,grade);
        auto compacted=synthetic;
        require(ar_grade::compact(compacted.data(),compacted.size()/3,grade),"owned in-place pack");
        require(!std::memcmp(ref.data(),compacted.data(),ref.size()),"pack exactly matches separate grade + byte rule");
        save(D+"/synthetic-"+c.name+".rgba",ref);
    }
    // Actual production shared-pool path, including a cancellation latch.
    // The synthetic image exceeds the real large-image threshold but no
    // extra image allocation is required by compact_for_render.
    std::vector<float> large(2'001'113u*3);
    for(size_t i=0;i<large.size();++i)large[i]=synthetic[i%synthetic.size()];
    const ar_grade::Controls mix(28,-19,53);
    const auto largeExpected=packed(large,mix);
    auto serial=large;
    require(ar_grade::compact_for_render(serial.data(),serial.size()/3,mix,nullptr,nullptr,1),"explicit serial budget");
    require(!std::memcmp(largeExpected.data(),serial.data(),largeExpected.size()),"serial budget exact");
    serial.clear();serial.shrink_to_fit();
    auto parallel=large;
    require(ar_grade::compact_for_render(parallel.data(),parallel.size()/3,mix),"actual large shared pool grade");
    require(!std::memcmp(largeExpected.data(),parallel.data(),largeExpected.size()),"actual shared pool bytes equal sequential oracle");
    std::atomic<int> largePolls{0};
    require(!ar_grade::compact_for_render(large.data(),large.size()/3,mix,
       [](void* p)->int{return ++*static_cast<std::atomic<int>*>(p)>5;},&largePolls),"actual large cancel must discard output");
    // True cancellation must never return a complete image after partial in-place compaction.
    auto interrupted=synthetic;int polls=0;
    require(!ar_grade::compact(interrupted.data(),interrupted.size()/3,ar_grade::Controls(30,40,50),
      [](void* p)->int{return ++*static_cast<int*>(p)>2;},&polls),"cancel must discard owned output");
    require(!ar_grade::valid(101,0,0)&&!ar_grade::valid(0,0,-1)&&!ar_grade::valid(0,NAN,0),"strict grade bounds");
    // Decode once through the real portable bridge; independently decode the
    // same DNG and call the real Android-equivalent shared engine flags.
    FD source{open(argv[2],O_RDONLY)};char temp[]="/tmp/ar-grade-proof-XXXXXX";
    FD scratch{mkstemp(temp)};require(source.v>=0&&scratch.v>=0,"source");unlink(temp);
    ARRawOptions raw{};ar_default_raw_options(&raw);
    raw.preview=1;raw.pixel_ceiling=350000;raw.edge_ceiling=600;raw.white_balance=3;raw.temperature_k=4200;raw.tint=1.15;
    ARRawInfo desc{};ARLinearRaw* decoded=nullptr;
    require(!ar_decode_raw_fd(source.v,scratch.v,&raw,nullptr,&desc,&decoded)&&desc.processed_bits==16,"real DNG");
    std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> rawOwner(decoded,ar_linear_raw_destroy);
    require(!lseek(source.v,0,SEEK_SET)&&!ftruncate(scratch.v,0)&&!lseek(scratch.v,0,SEEK_SET),"rewind source");
    argentroom::DecodeOptions d;d.whiteBalance=argentroom::WhiteBalanceMode::Custom;d.temperatureK=4200;d.tint=1.15;d.halfSize=true;d.maxLongEdge=600;d.inputScratchFd=scratch.v;d.admittedBytes=raw.admitted_bytes;
    auto linear=argentroom::decodeFromFd(source.v,d);require(linear.ok,"independent linear source");
    std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),ar_destroy);
    spk_engine* eng=nullptr;require(spk_engine_create(argv[1],&eng)==SPK_OK&&context,"shared engine");
    std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> owner(eng,spk_engine_destroy);
    auto base=AROptions{};ar_default_options(&base);base.film_id="kodak_portra_400";base.print_id="kodak_2383";base.film_ev=.5;
    base.camera_highlights=-15;base.camera_shadows=25;base.halation_amount=.75;base.headroom_ev=3;base.grain=0;
    spk_params p{};spk_default_params(&p);
    p.film_profile=base.film_id;p.print_profile=base.print_id;p.exposure_compensation_ev=.5;
    p.camera_tone_highlights=-15;p.camera_tone_shadows=25;p.halation_halation_amount=.75;p.halation_headroom_ev=3;
    p.scan_film=0;p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
    p.fast_render=1;p.grain_active=0;p.auto_exposure=1;p.gpu_export=SPK_GPU_EXPORT_OFF;
    spk_image input{linear.rgb.data(),linear.width,linear.height,SPK_CS_PROPHOTO},actual{};
    require(spk_simulate_cancellable(eng,&input,&p,&actual,[](void*){return 0;},nullptr)==SPK_OK,"actual shared optical render");
    const int w=actual.width,h=actual.height;
    std::vector<float> f(actual.data,actual.data+size_t(w)*h*3);spk_image_free(&actual);
    save(D+"/real.f32",f);
    std::ifstream prior(argv[3],std::ios::binary);
    std::vector<uint8_t> historical((std::istreambuf_iterator<char>(prior)),{});
    const auto neutral=packed(f,ar_grade::Controls(0,0,0));
    require(neutral==historical,"legacy raw print remains byte identical");
    for(const auto& c:cases){
        auto o=base;o.grade_saturation=c.saturation;o.grade_vibrance=c.vibrance;o.grade_gamut=c.gamut;
        Image image;require(!ar_render_linear_raw(context.get(),decoded,&o,nullptr,&image.v),"native integrated grade");
        auto expected=packed(f,ar_grade::Controls(c.saturation,c.vibrance,c.gamut));
        require(image.v.width==w&&image.v.height==h&&image.v.byte_count==expected.size()&&!std::memcmp(expected.data(),image.v.rgba,expected.size()),"actual grade path matches independently rendered source");
        save(D+"/real-"+c.name+".rgba",expected);
    }
    std::cout<<"PASS "<<sizeof(cases)/sizeof(cases[0])<<" grade groups, synthetic "<<synthetic.size()/3<<" pixels; independent real "<<w<<"x"<<h<<" RAW, unchanged default, cancellation and exact owned packing\n";
}
