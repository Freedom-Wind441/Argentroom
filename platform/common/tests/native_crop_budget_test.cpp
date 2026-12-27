// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
struct FD{int v;~FD(){if(v>=0)close(v);}};
int main(int argc,char**argv){
    if(argc!=2)return 2;
    FD input{open(argv[1],O_RDONLY)};char scratchName[]="/tmp/ar-crop-budget-XXXXXX";FD scratch{mkstemp(scratchName)};
    if(input.v<0||scratch.v<0)return 2;unlink(scratchName);
    ARRawOptions options{};ar_default_raw_options(&options);options.preview=1;options.pixel_ceiling=500000;
    options.edge_ceiling=1400;options.crop_active=1;options.crop_size_x=.294f;options.crop_size_y=.22f;
    options.admitted_bytes=352ull*1024*1024;
    ARRawInfo info{};ARLinearRaw* raw=nullptr;
    int rc=ar_decode_raw_fd(input.v,scratch.v,&options,nullptr,&info,&raw);
    std::printf("real budget 352 MiB proxy rc=%d actual decode %dx%d half-size=%d bits=%d error=%s\n",
        rc,info.width,info.height,info.half_size_requested,info.processed_bits,ar_last_error());
    bool ok=rc==0&&raw&&info.half_size_requested&&info.processed_bits==16;
    ar_linear_raw_destroy(raw);return ok?0:1;
}
