// SPDX-License-Identifier: GPL-3.0-or-later
// Ordinary real camera samples are explicitly supplied by the caller. The
// output is the complete actual decoded linear FP32 image, not an embedded JPEG.
#include "raw_decoder.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
using namespace argentroom;
struct FD{int fd;~FD(){if(fd>=0)close(fd);}};
int main(int argc,char**argv){
    if(argc!=3)return 2;
    FD source{open(argv[1],O_RDONLY)};char path[]="/tmp/ar-cr3-proof-XXXXXX";FD scratch{mkstemp(path)};
    if(source.fd<0||scratch.fd<0)return 3;unlink(path);
    DecodeOptions opts;opts.halfSize=false;opts.maxLongEdge=16384;opts.inputScratchFd=scratch.fd;
    opts.admittedBytes=1000ull*1024*1024;
    auto result=decodeFromFd(source.fd,opts);
    if(!result.ok){fprintf(stderr,"error %d %s\n",result.status,result.error.c_str());return 4;}
    if(result.width!=6000||result.height!=4000||result.rgb.size()!=size_t(6000)*4000*3||
       result.descriptor.processedBitsPerSample!=16||result.descriptor.effectiveBitsPerSample!=14||
       result.descriptor.halfSizeRequested||result.descriptor.outputSubsampleStep!=1)return 5;
    for(size_t i=0;i<result.rgb.size();i++)if(!std::isfinite(result.rgb[i]))return 6;
    auto fp=fopen(argv[2],"wb");if(!fp)return 7;
    bool okay=fwrite(result.rgb.data(),sizeof(float),result.rgb.size(),fp)==result.rgb.size();
    if(fclose(fp)!=0||!okay)return 8;
    printf("native %dx%d, effective=%d processed=%d, complete float bytes=%zu\n",result.width,result.height,
        result.descriptor.effectiveBitsPerSample,result.descriptor.processedBitsPerSample,result.rgb.size()*sizeof(float));
    return 0;
}
