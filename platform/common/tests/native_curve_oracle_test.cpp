// SPDX-License-Identifier: GPL-3.0-or-later
#include "../NativeToneCurveMath.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
static uint32_t word(std::istream& s){
    uint8_t p[4]{};s.read(reinterpret_cast<char*>(p),4);assert(s.good());
    return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|uint32_t(p[3]);
}
static float real(std::istream& s){auto bits=word(s);float x;std::memcpy(&x,&bits,4);return x;}
static bool bitsEqual(float a,float b){return std::memcmp(&a,&b,4)==0;}
int main(int argc,char**argv){
    if(argc!=2)return 2;
    std::ifstream in(argv[1],std::ios::binary);assert(in);
    assert(word(in)==0x41524356);const auto groups=word(in);
    uint64_t rawCoordinates=0,rawSamples=0,mismatch=0;
    float biggest=0;
    for(uint32_t i=0;i<groups;++i){
        const auto contrast=real(in);ar_curve::Channel channel;
        channel.count=int(word(in));assert(channel.count>=0&&channel.count<=ar_curve::max_points);
        for(int k=0;k<channel.count;++k)channel.points[k]={real(in),real(in)};
        assert(ar_curve::valid(channel)&&ar_curve::valid_contrast(contrast));
        const auto actual=ar_curve::compose_master(channel,contrast);
        const int expected=int(word(in));assert(actual.count==expected);
        for(int k=0;k<expected;++k){
            const auto x=real(in),y=real(in);rawCoordinates+=2;
            for(auto pair:{std::pair<float,float>{x,actual.points[k].x},{y,actual.points[k].y}}){
                if(!bitsEqual(pair.first,pair.second)){
                    biggest=std::max(biggest,std::abs(pair.first-pair.second));++mismatch;
                    if(mismatch<6)std::fprintf(stderr,"group %u contrast %.9g expected %.9g actual %.9g\n",i,contrast,pair.first,pair.second);
                }
            }
        }
        std::array<float,256> samples{};ar_curve::sample(channel,samples.data(),256);
        for(auto x:samples){const auto expect=real(in);++rawSamples;if(!bitsEqual(x,expect)){++mismatch;biggest=std::max(biggest,std::abs(x-expect));}}
    }
    assert(in.peek()==EOF);
    std::cout<<"Actual Android production curve groups "<<groups<<", float coordinates "<<rawCoordinates<<", channel samples "<<rawSamples
        <<", differing bit patterns "<<mismatch<<", max absolute error "<<biggest<<"\n";
    return mismatch?1:0;
}
