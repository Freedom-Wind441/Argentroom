// SPDX-License-Identifier: GPL-3.0-only
#include "raw_decoder.h"
#include <fcntl.h>
#include <unistd.h>
#include <fstream>
#include <cstdio>
int main(int argc,char**argv){
 if(argc!=3)return 2;
 int fd=open(argv[1],O_RDONLY);if(fd<0)return 3;
 argentroom::DecodeOptions options;options.whiteBalance=argentroom::WhiteBalanceMode::AsShot;options.halfSize=false;options.admittedBytes=2ull<<30;
 auto r=argentroom::decodeFromFd(fd,options);close(fd);
 if(!r.ok){std::printf("status %d %s\n",r.status,r.error.c_str());return 4;}
 std::printf("%dx%d %s samples=%zu bits=%d\n",r.width,r.height,r.colorSpace.c_str(),r.rgb.size(),r.descriptor.processedBitsPerSample);
 std::ofstream f(argv[2],std::ios::binary);f.write((const char*)r.rgb.data(),r.rgb.size()*sizeof(float));return f.good()?0:5;
}
