// SPDX-License-Identifier: GPL-3.0-or-later
// Host-only baseline/candidate binary output proof; no hash-only comparisons.
#include "ARBridge.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include <fcntl.h>
#include <unistd.h>
#include <sys/resource.h>
namespace {
void require(bool b,const char* label){if(!b){std::cerr<<label<<": "<<ar_last_error()<<'\n';std::exit(1);}}
long peak(){struct rusage use{};getrusage(RUSAGE_SELF,&use);return use.ru_maxrss;}
struct FD {int fd; ~FD(){if(fd>=0)close(fd);}};
struct Image {ARImage image{};~Image(){ar_image_free(&image);}};
using Clock=std::chrono::steady_clock;
void emit(std::ofstream& sink,const std::string& label,const ARImage& image){
    require(image.rgba&&image.width>0&&image.height>0&&image.byte_count==size_t(image.width)*image.height*4,"image shape");
    const uint32_t dims[]={static_cast<uint32_t>(image.width),static_cast<uint32_t>(image.height)};
    sink.write(label.data(),label.size());sink.put('\0');sink.write(reinterpret_cast<const char*>(dims),sizeof(dims));
    sink.write(reinterpret_cast<const char*>(image.rgba),image.byte_count);require(sink.good(),"output write");
    std::cout<<label<<" "<<image.width<<"x"<<image.height<<" bytes="<<image.byte_count<<'\n';
}
void geometry(ARContext* context,std::ofstream& sink){
    std::vector<uint8_t> input(193*257*4);
    for(size_t i=0;i<input.size()/4;i++){
        input[i*4]=i%251;input[i*4+1]=(i/7)%256;input[i*4+2]=(i/23)%256;input[i*4+3]=255;
    }
    const auto copy=input;
    const char* edges[]={"135","135_half","120_645","120_6x6","120_6x7","120_6x8","120_6x9","135_xpan","120_6x12","120_6x17"};
    AROptions p{};ar_default_options(&p);p.auto_exposure=1;
    for(int mode=0;mode<4;++mode){
        p.film_id=mode%2?"kodak_portra_400":"fujifilm_velvia_100";p.fast=mode<2;p.grain=1;
        p.camera_shadows=23;p.film_ev=.25f;p.print_ev=-.1f;p.halation_amount=1.2f;
        p.crop_active=mode==3;p.crop_center_x=.55f;p.crop_center_y=.48f;p.crop_size_x=.75f;p.crop_size_y=.6f;
        for(int encoding=1;encoding<=3;++encoding){
            Image img;require(ar_render_jpeg_color(context,input.data(),input.size(),257,193,encoding,&p,nullptr,&img.image)==0,"jpeg render");
            emit(sink,"jpeg-"+std::to_string(mode)+"-"+std::to_string(encoding),img.image);
        }
    }
    ar_default_options(&p);p.film_id="kodak_portra_400";p.grain=1;p.fast=1;p.frame_fog=.7f;p.frame_leaks=.6f;
    for(auto edge:edges)for(bool portrait:{false,true}){
        p.frame_format=edge;Image img;
        require(ar_render(context,input.data(),input.size(),portrait?193:257,portrait?257:193,&p,nullptr,&img.image)==0,"edge render");
        emit(sink,std::string(edge)+(portrait?"-portrait":"-landscape"),img.image);
    }
    p.frame_format=nullptr;auto* cancel=ar_cancel_create();ar_cancel_request(cancel);
    Image cancelled;require(ar_render(context,input.data(),input.size(),257,193,&p,cancel,&cancelled.image)==7&&!cancelled.image.rgba,"cancel no publication");ar_cancel_destroy(cancel);
    require(input==copy,"immutable input");
}
void raw(ARContext* context,std::ofstream& sink,const char* path,int cap,bool fast){
    FD source{open(path,O_RDONLY)};char tmp[]="/tmp/ar-pack-proof-XXXXXX";FD scratch{mkstemp(tmp)};
    require(source.fd>=0&&scratch.fd>=0,"raw fd");unlink(tmp);
    ARRawOptions options{};ar_default_raw_options(&options);options.preview=0;options.pixel_ceiling=cap;options.edge_ceiling=9000;
    options.admitted_bytes=1400ull*1024*1024;
    ARRawInfo info{};ARLinearRaw* decoded=nullptr;
    auto start=Clock::now();require(ar_decode_raw_fd(source.fd,scratch.fd,&options,nullptr,&info,&decoded)==0,"real raw decode");
    const auto decodedAt=Clock::now();std::unique_ptr<ARLinearRaw,decltype(&ar_linear_raw_destroy)> owner(decoded,&ar_linear_raw_destroy);
    require(info.processed_bits==16&&info.half_size_requested==0,"actual full RAW precision");
    AROptions recipe{};ar_default_options(&recipe);recipe.film_id="kodak_portra_400";recipe.fast=fast;recipe.grain=1;
    Image output;const long peakBefore=peak();require(ar_render_linear_raw(context,decoded,&recipe,nullptr,&output.image)==0,"actual raw develop");
    const long peakAfter=peak();const auto rendered=Clock::now();
    std::cerr<<"raw active="<<info.width<<"x"<<info.height<<" effective_bits="<<info.effective_bits<<" processed_bits="<<info.processed_bits
        <<" cap="<<cap<<" fast="<<fast<<" decode_ms="<<std::chrono::duration<double,std::milli>(decodedAt-start).count()
        <<" render_ms="<<std::chrono::duration<double,std::milli>(rendered-decodedAt).count()
        <<" peak_before_kib="<<peakBefore<<" peak_after_kib="<<peakAfter<<'\n';
    emit(sink,"raw",output.image);
}
}
int main(int argc,char**argv){
    if(argc!=4&&argc!=7)return 2;
    std::unique_ptr<ARContext,decltype(&ar_destroy)> context(ar_create(argv[1]),&ar_destroy);require(bool(context),"engine");
    std::ofstream sink(argv[3],std::ios::binary|std::ios::trunc);require(sink.good(),"binary sink");
    if(std::strcmp(argv[2],"geometry")==0&&argc==4)geometry(context.get(),sink);
    else if(std::strcmp(argv[2],"raw")==0&&argc==7)raw(context.get(),sink,argv[4],std::atoi(argv[5]),std::atoi(argv[6])!=0);
    else return 2;
    sink.close();require(sink.good(),"close output");
}
