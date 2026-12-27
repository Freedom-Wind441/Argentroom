/* Native RAW acceptance specimen runner; CC0 samples kept OUTSIDE git. GPL-3.0-or-later. */
#include "ARBridge.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <chrono>
#include <iostream>
#include <fstream>
#include <cstring>
#include <vector>
#include <algorithm>
#include <pthread.h>
struct Fd { int fd; ~Fd(){if(fd>=0) close(fd);} };
static int runMatrix(int argc,char**argv) {
    if(argc<3||ar_raw_available()!=1) return 2;
    ARContext* ctx=ar_create(argv[1]);
    if(!ctx){std::cerr<<ar_last_error()<<'\n';return 2;}
    int failures=0;
    for(int i=2;i<argc;++i) {
        for(int preview:{1,0}) {
            Fd fd{open(argv[i],O_RDONLY)};
            if(fd.fd<0){++failures;continue;}
            char temp[]="/tmp/arraw-XXXXXX"; Fd scratch{mkstemp(temp)};
            if(scratch.fd<0){++failures;continue;}unlink(temp);
            AROptions recipe{};ar_default_options(&recipe);recipe.grain=0;
            ARRawOptions raw{};ar_default_raw_options(&raw);raw.preview=preview;
            raw.pixel_ceiling=preview?2'000'000:3'000'000;
            raw.edge_ceiling=preview?1400:9000;
            raw.admitted_bytes=1400ull*1024*1024;
            ARImage out{};ARRawInfo info{};
            auto start=std::chrono::steady_clock::now();
            int rc=ar_render_raw_fd(ctx,fd.fd,scratch.fd,&raw,&recipe,nullptr,&info,&out);
            auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            unsigned min=255,max=0;uint64_t hash=14695981039346656037ull;
            if(!rc) for(size_t k=0;k<out.byte_count;k++) {
                if(k%4!=3){min=std::min(min,unsigned(out.rgba[k]));max=std::max(max,unsigned(out.rgba[k]));}
                else if(out.rgba[k]!=255)++failures;
                hash=(hash^out.rgba[k])*1099511628211ull;
            }
            bool ok=!rc && out.rgba && out.width>0 && out.height>0 && uint64_t(out.width)*out.height<=uint64_t(raw.pixel_ceiling) && info.processed_bits==16 && out.width<=info.width && out.height<=info.height && max>min;
            std::cout<<(ok?"PASS":"FAIL")<<" "<<argv[i]<<" preview="<<preview<<" decoded="<<info.width<<"x"<<info.height
              <<" output="<<out.width<<"x"<<out.height<<" stored_bits="<<info.stored_bits
              <<" linear_domain_max="<<info.linearized_maximum<<" linear_distinct="<<info.linearization_distinct_values
              <<" effective_bits="<<info.effective_bits<<" processed_bits="<<info.processed_bits
              <<" layout="<<info.pixel_layout<<" packing="<<info.packing<<" compression="<<info.compression<<" proxy="<<info.half_size_requested
              <<" step="<<info.subsample_step<<" decode_status="<<info.decode_status<<" libraw_code="<<info.libraw_code
              <<" ms="<<elapsed<<" range="<<min<<".."<<max<<" fnv="<<std::hex<<hash<<std::dec<<" rc="<<rc<<" "<<ar_last_error()<<std::endl;
            if(!ok)++failures;
            if(ok) {
                std::string path=std::string(argv[i])+(preview?".preview.ppm":".export.ppm");
                std::ofstream ppm(path,std::ios::binary);ppm<<"P6\n"<<out.width<<" "<<out.height<<"\n255\n";
                for(size_t k=0;k<out.byte_count;k+=4)ppm.write(reinterpret_cast<char*>(out.rgba+k),3);
            }
            ar_image_free(&out);
        }
    }
    ar_destroy(ctx); return failures?1:0;
}


// Reproduce the small cooperative worker-stack constraints of iOS instead of
// relying on the host main thread's much larger stack.
int main(int argc,char**argv) {
    if(argc<2 || std::strcmp(argv[1],"--small-stack")!=0) return runMatrix(argc,argv);
    struct Work { int argc; char**argv; int result=2; } work{argc-1,argv+1};
    pthread_attr_t attr;
    if(pthread_attr_init(&attr)!=0) return 2;
    int rc=pthread_attr_setstacksize(&attr,512U*1024U);
    pthread_t thread{};
    if(rc==0) rc=pthread_create(&thread,&attr,+[](void* context)->void*{
        auto& w=*static_cast<Work*>(context);
        w.result=runMatrix(w.argc,w.argv);
        return nullptr;
    },&work);
    pthread_attr_destroy(&attr);
    if(rc!=0 || pthread_join(thread,nullptr)!=0) return 2;
    return work.result;
}
