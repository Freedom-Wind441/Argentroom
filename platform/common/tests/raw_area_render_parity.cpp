// SPDX-License-Identifier: GPL-3.0-or-later
// Real licensed RAW source A/B harness; compile this against unmodified and
// candidate portable C ABI. Compare the emitted bytes, not only hashes.
#include "ARBridge.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <fcntl.h>
#include <unistd.h>
#include <sys/resource.h>
namespace {
void require(bool ok,const char* reason){if(!ok){std::cerr<<reason<<": "<<ar_last_error()<<'\n';std::exit(1);}}
long peak(){struct rusage r{};getrusage(RUSAGE_SELF,&r);return r.ru_maxrss;}
struct FD{int fd;~FD(){if(fd>=0)close(fd);}};
struct Image{ARImage r{};~Image(){ar_image_free(&r);}};
void emit(std::ofstream& f,const ARImage& im){
    require(im.rgba&&im.width>0&&im.height>0&&im.byte_count==size_t(im.width)*im.height*4,"real output geometry");
    const uint32_t dims[]={uint32_t(im.width),uint32_t(im.height)};
    f.write(reinterpret_cast<const char*>(dims),sizeof(dims));f.write(reinterpret_cast<const char*>(im.rgba),im.byte_count);
    require(f.good(),"proof write");
    std::cout<<im.width<<'x'<<im.height<<" bytes="<<im.byte_count<<'\n';
}
}
int main(int argc,char**argv){
    if(argc!=6)return 2;
    std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),&ar_destroy);require(bool(context),"engine");
    const int scenario=std::atoi(argv[4]),cap=std::atoi(argv[5]);require(scenario>=0&&scenario<=2&&cap>0,"known scenario");
    ARRawOptions opts{};ar_default_raw_options(&opts);opts.admitted_bytes=1400ull*1024*1024;
    opts.preview=scenario==1;opts.edge_ceiling=opts.preview?1400:9000;opts.pixel_ceiling=cap;
    AROptions recipe{};ar_default_options(&recipe);recipe.film_id=scenario==2?"fujifilm_velvia_100":"kodak_portra_400";
    recipe.fast=scenario!=2;recipe.grain=1;recipe.film_ev=-0.3f;
    if(scenario==1){opts.crop_active=1;opts.crop_size_x=.294f;opts.crop_size_y=.22f;opts.white_balance=3;opts.temperature_k=4200;opts.tint=1.07;
        recipe.crop_active=1;recipe.crop_center_x=.5f;recipe.crop_center_y=.5f;recipe.crop_size_x=opts.crop_size_x;recipe.crop_size_y=opts.crop_size_y;}
    FD source{open(argv[2],O_RDONLY)};char name[]="/tmp/ar-area-proof-XXXXXX";FD scratch{mkstemp(name)};
    require(source.fd>=0&&scratch.fd>=0,"source/scratch descriptors");unlink(name);
    // Cancelled before decode must not publish any partial result.
    auto* cancel=ar_cancel_create();ar_cancel_request(cancel);ARRawInfo rejected{};ARLinearRaw* none=nullptr;
    require(ar_decode_raw_fd(source.fd,scratch.fd,&opts,cancel,&rejected,&none)==7&&none==nullptr,"cancel no publication");ar_cancel_destroy(cancel);
    ARRawInfo info{};ARLinearRaw* decoded=nullptr;const auto start=std::chrono::steady_clock::now();
    require(ar_decode_raw_fd(source.fd,scratch.fd,&opts,nullptr,&info,&decoded)==0,"real RAW decode");
    std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> owner(decoded,&ar_linear_raw_destroy);
    require(info.processed_bits==16,"real linear 16-bit source");
    require(opts.preview||!info.half_size_requested,"no reduced export source");
    const auto decodeEnd=std::chrono::steady_clock::now();const long decodePeak=peak();
    std::ofstream f(argv[3],std::ios::binary|std::ios::trunc);require(f.good(),"proof output path");
    const int32_t geometry[]={info.width,info.height,info.effective_bits,info.processed_bits,info.half_size_requested,info.subsample_step};
    f.write(reinterpret_cast<const char*>(geometry),sizeof(geometry));
    {Image reference;require(ar_linear_raw_reference_crop(decoded,&recipe,nullptr,&reference.r)==0,"actual linear reference");
    require(uint64_t(reference.r.width)*reference.r.height<=uint64_t(cap),"reference cap");emit(f,reference.r);}
    const auto referenceEnd=std::chrono::steady_clock::now();
    {Image output;require(ar_render_linear_raw(context.get(),decoded,&recipe,nullptr,&output.r)==0,"actual film development");
    require(uint64_t(output.r.width)*output.r.height<=uint64_t(cap),"develop cap");emit(f,output.r);}
    f.close();require(f.good(),"proof close");
    std::cerr<<"scenario="<<scenario<<" raw="<<info.width<<'x'<<info.height<<" bits="<<info.effective_bits<<"->"<<info.processed_bits
      <<" half="<<info.half_size_requested<<" cap="<<cap<<" decode_peak_KiB="<<decodePeak<<" total_peak_KiB="<<peak()
      <<" decode_ms="<<std::chrono::duration<double,std::milli>(decodeEnd-start).count()<<" ref_ms="<<std::chrono::duration<double,std::milli>(referenceEnd-decodeEnd).count()
      <<" develop_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-referenceEnd).count()<<'\n';
}
