// SPDX-License-Identifier: GPL-3.0-or-later
// Normal CC0 camera files only, plus ordinary shortened byte copies.
// The independent pinned original-file SHA verification is in the fixture
// manifest. FNV uses little-endian numerical sensor values on every host.
#include "libraw/libraw.h"
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>
static uint64_t sensor_hash(LibRaw& raw){
    const size_t count=size_t(raw.imgdata.sizes.raw_width)*raw.imgdata.sizes.raw_height;
    const auto* pixels=raw.imgdata.rawdata.raw_image;
    if(!count||!pixels)std::exit(2);
    uint64_t fnv=14695981039346656037ull;
    for(size_t i=0;i<count;i++){
        fnv=(fnv^(pixels[i]&255))*1099511628211ull;
        fnv=(fnv^(pixels[i]>>8))*1099511628211ull;
    }
    return fnv;
}
int main(int argc,char** argv){
    if(argc!=4)return 2;
    const int widths[]={5220,5220,5240};
    // Values from independent official source comparator, not candidate output.
    constexpr uint64_t expected[]={0xafd4ad2043a097caULL,0x8e54b859f7c09c89ULL,0xf2b867671cc7c7d0ULL};
    for(int i=1;i<argc;i++){
        std::ifstream input(argv[i],std::ios::binary);
        std::vector<unsigned char> data((std::istreambuf_iterator<char>(input)),{});
        if(data.size()<4096)return 2;
        LibRaw raw;
        if(raw.open_buffer(data.data(),data.size())||raw.unpack()||
           raw.imgdata.sizes.raw_width!=widths[i-1]||raw.imgdata.sizes.raw_height!=3912)return 1;
        const uint64_t value=sensor_hash(raw);
        std::cout<<argv[i]<<" sensor FNV "<<std::hex<<value<<std::dec<<std::endl;
        if(value!=expected[i-1])return 1;
        for(size_t tail:{1,4,64,4096}){
            std::vector<unsigned char> shortened(data.begin(),data.end()-tail);
            LibRaw truncated;
            int rc=truncated.open_buffer(shortened.data(),shortened.size());
            if(!rc)rc=truncated.unpack();
            if(!rc)return 1;
        }
    }
    std::cout<<"PASS ordinary Olympus full-source sensor digest and all 12 genuine tail truncations"<<std::endl;
}
