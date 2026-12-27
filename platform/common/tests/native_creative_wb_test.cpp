// SPDX-License-Identifier: GPL-3.0-or-later
// Same finite linear input for actual Android Kotlin matrix/application and
// genuine native render. Prove metering order, ownership, source/reference
// preservation, disposable cancellation, and true JPEG input route.
#include "ARBridge.h"
#include "CreativeWhiteBalance.h"
#include "DisplayPacking.h"
#include "raw_decoder.h"
#include "spektra.h"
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
struct Pixels{int w,h;std::vector<uint8_t> v;bool operator==(const Pixels& x)const{return w==x.w&&h==x.h&&v==x.v;}};
Pixels pixels(const ARImage& v){return {v.width,v.height,{v.rgba,v.rgba+v.byte_count}};}
template<typename T> void save(const std::string& path,const T* data,size_t n){
 std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(data),n*sizeof(T));require(bool(f),"save WB evidence");
}
struct WB {const char* name;float temp,tint;};
constexpr WB cases[]={{"neutral",0,0},{"epsilon",.0005f,-.0005f},{"warm",35,-20},{"cold",-35,20},
 {"warm-max",100,0},{"cold-max",-100,0},{"green",0,-100},{"magenta",0,100},{"mix",82,73},
 {"mix-cold",-90,-75},{"fraction",.125f,-.27f}};
}
int main(int argc,char**argv){
 if(argc!=5&&argc!=6)return 2;
 const std::string output=argv[4];
 std::vector<float> synthetic;
 for(float r:{-.1f,0.f,.0001f,.04f,.18f,.8f,1.f,1.2f})for(float g:{-.08f,0.f,.18f,.7f,1.4f})for(float b:{-.02f,0.f,.12f,.5f,1.f})synthetic.insert(synthetic.end(),{r,g,b});
 uint32_t rng=0x7194b3e1u;
 for(int i=0;i<32768*3;++i){rng=rng*1664525u+1013904223u;synthetic.push_back(float(rng>>8)/16777215.f);}
 auto wbFixtures=[&](const char* kind,const std::vector<float>& values){
  save(output+"/"+kind+".f32",values.data(),values.size());
  for(const auto& c:cases){
   const auto mat=ar_wb::matrix(c.temp,c.tint);std::vector<float> v=values;
   require(ar_wb::apply(v.data(),v.size()/3,c.temp,c.tint),"actual WB apply");
   save(output+"/matrix-"+c.name+".f32",mat.data(),mat.size());
   save(output+"/"+kind+"-"+c.name+".f32",v.data(),v.size());
  }
 };
 wbFixtures("synthetic",synthetic);
 FD source{open(argv[2],O_RDONLY)};char temp[]="/tmp/ar-wb-proof-XXXXXX";
 FD scratch{mkstemp(temp)};require(source.v>=0&&scratch.v>=0,"source");unlink(temp);
 ARRawOptions raw{};ar_default_raw_options(&raw);raw.preview=1;raw.pixel_ceiling=350000;raw.edge_ceiling=600;raw.white_balance=3;raw.temperature_k=4200;raw.tint=1.15;
 auto decode=[&](){
    require(!lseek(source.v,0,SEEK_SET)&&!ftruncate(scratch.v,0)&&!lseek(scratch.v,0,SEEK_SET),"rewind actual source");
    ARRawInfo desc{};ARLinearRaw* p=nullptr;
    require(!ar_decode_raw_fd(source.v,scratch.v,&raw,nullptr,&desc,&p)&&desc.processed_bits==16,"true RAW decode");
    return std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)>(p,ar_linear_raw_destroy);
 };
 auto original=decode();
 require(ar_linear_raw_pixel_count(original.get())==504u*378u,"actual retained pixel count rather than original decode dimensions");
 auto ref=[&](const ARLinearRaw* p){Image i;require(!ar_linear_raw_reference(p,nullptr,&i.v),"original scene reference");return pixels(i.v);};
 const auto originalRef=ref(original.get());
 save(output+"/real-reference.rgba",originalRef.v.data(),originalRef.v.size());
 std::cout<<"actual reference "<<originalRef.w<<"x"<<originalRef.h<<"\n";
 require(!lseek(source.v,0,SEEK_SET)&&!ftruncate(scratch.v,0)&&!lseek(scratch.v,0,SEEK_SET),"rewind actual source");
 argentroom::DecodeOptions d;d.whiteBalance=argentroom::WhiteBalanceMode::Custom;d.temperatureK=4200;d.tint=1.15;d.halfSize=true;d.maxLongEdge=600;d.inputScratchFd=scratch.v;d.admittedBytes=raw.admitted_bytes;
 auto linear=argentroom::decodeFromFd(source.v,d);require(linear.ok,"independent decoded scene");
 std::vector<float> input(linear.rgb.data(),linear.rgb.data()+linear.rgb.size());
 wbFixtures("real",input);
 std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),ar_destroy);
 spk_engine* eng=nullptr;require(spk_engine_create(argv[1],&eng)==SPK_OK&&context,"shared engine");
 std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)> engine(eng,spk_engine_destroy);
 AROptions base{};ar_default_options(&base);base.film_id="kodak_portra_400";base.print_id="kodak_2383";base.film_ev=.5;
 base.camera_highlights=-15;base.camera_shadows=25;base.halation_amount=.75;base.headroom_ev=3;base.grain=0;
 auto oracle=[&](std::vector<float> f,int w,int h,const AROptions& o){
   require(ar_wb::apply(f.data(),f.size()/3,o.creative_temperature,o.creative_tint),"independent input adjustment");
   spk_params p{};spk_default_params(&p);
   p.film_profile=o.film_id;p.print_profile=o.print_id;p.exposure_compensation_ev=.5;p.camera_tone_highlights=-15;p.camera_tone_shadows=25;
   p.halation_halation_amount=.75;p.halation_headroom_ev=3;p.scan_film=0;p.input_cctf_decoding=0;p.output_color_space=SPK_CS_SRGB;p.output_cctf_encoding=1;
   p.fast_render=1;p.grain_active=0;p.auto_exposure=1;p.gpu_export=SPK_GPU_EXPORT_OFF;
   if(o.crop_active){p.crop=1;p.crop_center[0]=o.crop_center_x;p.crop_center[1]=o.crop_center_y;p.crop_size[0]=o.crop_size_x;p.crop_size[1]=o.crop_size_y;}
   spk_image source{f.data(),w,h,SPK_CS_PROPHOTO},actual{};
   require(spk_simulate_cancellable(eng,&source,&p,&actual,[](void*){return 0;},nullptr)==SPK_OK,"transformed input before meter and crop");
   Pixels v{actual.width,actual.height,{}};v.v.reserve(size_t(v.w)*v.h*4);
   for(int i=0;i<v.w*v.h;++i){for(int c=0;c<3;++c)v.v.push_back(ar_display::byte(actual.data[3*i+c]));v.v.push_back(255);}
   spk_image_free(&actual);return v;
 };
 auto render=[&](const ARLinearRaw* p,const AROptions& o){Image i;require(!ar_render_linear_raw(context.get(),p,&o,nullptr,&i.v),"native immutable render");return pixels(i.v);};
 auto neutral=render(original.get(),base);
 std::ifstream old(argv[3],std::ios::binary);
 require(neutral.v==std::vector<uint8_t>((std::istreambuf_iterator<char>(old)),{}),"historical RAW neutral bytes");
 for(const auto& c:cases){
   auto recipe=base;recipe.creative_temperature=c.temp;recipe.creative_tint=c.tint;
   auto got=render(original.get(),recipe);
   require(got==oracle(input,linear.width,linear.height,recipe),"same pre-meter linear transform path");
   if(ar_wb::neutral(c.temp,c.tint))require(got==neutral,"neutral bypass");else require(!(got==neutral),"selected WB changes actual film render");
   require(ref(original.get())==originalRef,"unchanged real reference after each edit");
   save(output+"/render-"+c.name+".rgba",got.v.data(),got.v.size());
 }
 auto creative=base;creative.creative_temperature=35;creative.creative_tint=-20;
 auto crop=creative;crop.crop_active=1;crop.crop_center_x=.5;crop.crop_center_y=.5;crop.crop_size_x=.55;crop.crop_size_y=.4;
 require(render(original.get(),crop)==oracle(input,linear.width,linear.height,crop),"full source creative meter then true crop");
 Image cancelledImage;
 std::unique_ptr<ARCancel,decltype(&ar_cancel_destroy)> cancel(ar_cancel_create(),ar_cancel_destroy);ar_cancel_request(cancel.get());
 require(ar_render_linear_raw(context.get(),original.get(),&creative,cancel.get(),&cancelledImage.v)==SPK_ERR_CANCELLED&&!cancelledImage.v.rgba,"cancel immutable render");
 require(ref(original.get())==originalRef,"cancel preserves reference");
 auto prepared=decode();
 require(!ar_prepare_linear_raw_creative(prepared.get(),&creative,nullptr),"prepare exclusive source");
 require(!ar_prepare_linear_raw_creative(prepared.get(),&creative,nullptr),"idempotent same matrix");
 require(ar_prepare_linear_raw_creative(prepared.get(),&base,nullptr)!=0,"reject changing a prepared source");
 Image failReference;require(ar_linear_raw_reference(prepared.get(),nullptr,&failReference.v)!=0&&!failReference.v.rgba,"prepared source cannot masquerade as original");
 require(render(prepared.get(),creative)==render(original.get(),creative),"prepared source applied exactly once");
 auto vision=creative;vision.film_id="kodak_vision3_500t";
 require(render(prepared.get(),vision)==render(original.get(),vision),"same prepared input legitimate across two stocks");
 Image failReuse;require(ar_render_linear_raw(context.get(),prepared.get(),&base,nullptr,&failReuse.v)!=0,"mismatched WB cannot reuse prepared source");
 Image used;require(!ar_render_linear_raw_consuming(context.get(),prepared.get(),&creative,nullptr,&used.v),"consume matching prepared source");
 require(pixels(used.v)==render(original.get(),creative),"prepared consumption matches");
 require(ar_render_linear_raw(context.get(),prepared.get(),&creative,nullptr,&failReuse.v)!=0,"consumed source cannot be developed again");
 require(ar_linear_raw_pixel_count(prepared.get())==0u,"consumed source no longer has retained pixels");
 auto disposable=decode();Image actual;
 require(!ar_render_linear_raw_consuming(context.get(),disposable.get(),&crop,nullptr,&actual.v),"true one-shot raw");
 require(pixels(actual.v)==render(original.get(),crop),"disposable crop actual same");
 require(ar_linear_raw_reference(disposable.get(),nullptr,&failReference.v)!=0,"consumed reference refused");
 auto cancelledOne=decode();Image noOutput;
 require(ar_render_linear_raw_consuming(context.get(),cancelledOne.get(),&creative,cancel.get(),&noOutput.v)==SPK_ERR_CANCELLED&&!noOutput.v.rgba,"cancel one-shot discards source");
 require(ar_linear_raw_reference(cancelledOne.get(),nullptr,&failReference.v)!=0,"cancel cannot reuse partially transformed source");
 // True finite managed linear input; a large borrowed source is refused
 // before copying, while the explicitly disposable path is permitted.
 std::vector<float> large((ar_wb::max_borrowed_pixels+1)*3,.15f);
 Image bad;require(ar_render_linear_romm(context.get(),large.data(),large.size(),int(ar_wb::max_borrowed_pixels+1),1,&creative,nullptr,&bad.v)==SPK_ERR_OOM&&!bad.v.rgba,"large borrow refused");
 require(large.front()==.15f&&large.back()==.15f,"borrow refusal does not transform source");
 if(argc==6){
   // Pixel bytes are actually decoded from an sRGB JPEG generated from
   // the genuine scene reference (not a second independent camera shot).
   std::ifstream j(argv[5],std::ios::binary);
   std::vector<uint8_t> rgba((std::istreambuf_iterator<char>(j)),{});
   require(rgba.size()==originalRef.v.size(),"actual decoded JPEG size");
   const auto retained=rgba;
   std::vector<float> romm(rgba.size()/4*3);
   for(size_t i=0;i<rgba.size()/4;++i){
      float v[3];
      for(int c=0;c<3;++c){double x=rgba[i*4+c]/255.;v[c]=float(x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4));}
      romm[i*3]=.529280406f*v[0]+.330152986f*v[1]+.140566608f*v[2];
      romm[i*3+1]=.098366222f*v[0]+.873463955f*v[1]+.028169824f*v[2];
      romm[i*3+2]=.016875341f*v[0]+.117659414f*v[1]+.865465245f*v[2];
   }
   wbFixtures("jpeg",romm);
   Image jpeg,bound,once,legacy;
   require(!ar_render_jpeg_srgb(context.get(),rgba.data(),rgba.size(),originalRef.w,originalRef.h,&creative,nullptr,&jpeg.v),"actual JPEG creative path");
   require(!ar_render_linear_romm(context.get(),romm.data(),romm.size(),originalRef.w,originalRef.h,&creative,nullptr,&bound.v),"actual borrowed ROMM");
   auto disposableRom=romm;
   require(!ar_render_linear_romm_disposable(context.get(),disposableRom.data(),disposableRom.size(),originalRef.w,originalRef.h,&creative,nullptr,&once.v),"actual disposable ROMM");
   require(pixels(jpeg.v)==pixels(bound.v)&&pixels(bound.v)==pixels(once.v)&&pixels(jpeg.v)==oracle(romm,originalRef.w,originalRef.h,creative),"JPEG and managed source use same actual WB before metering");
   require(rgba==retained&&romm!=disposableRom,"JPEG byte source preserved; disposable linear copy transformed");
   auto prepare=romm;Image proof;
   require(!ar_prepare_linear_romm_creative(prepare.data(),prepare.size(),creative.creative_temperature,creative.creative_tint,nullptr),
      "exclusive contact-sheet input preparation");
   require(prepare==disposableRom,"prepared contact input matches once-transformed source");
   require(!ar_render_linear_romm(context.get(),prepare.data(),prepare.size(),originalRef.w,originalRef.h,&base,nullptr,&proof.v),
      "prepared contact sheet renders without second WB");
   require(pixels(proof.v)==pixels(jpeg.v),"prepared contact sheet actual JPEG byte parity");
   require(ar_render(context.get(),rgba.data(),rgba.size(),originalRef.w,originalRef.h,&creative,nullptr,&legacy.v)!=0&&!legacy.v.rgba,"legacy unverified SDR route refused");
   save(output+"/jpeg-render-warm.rgba",jpeg.v.rgba,jpeg.v.byte_count);
 }
 std::cout<<"PASS "<<sizeof(cases)/sizeof(cases[0])<<" actual native WB controls, exact RAW neutral and before meter/crop, shared/prepared/disposable states and cancellation, bounded borrow\n";
}
