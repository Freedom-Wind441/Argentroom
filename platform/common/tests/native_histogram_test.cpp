// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARBridge.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>
namespace {
void check(bool b){if(!b){std::cerr<<"Histogram check failed\n";std::exit(1);}}
void verify(const std::vector<uint8_t>& pixels,int w,int h,uint32_t limit){
    ARDisplayHistogram got{};
    check(ar_display_histogram(pixels.data(),pixels.size(),w,h,limit,&got)==0);
    const uint64_t n=uint64_t(w)*h,s=std::min<uint64_t>(n,limit);
    ARDisplayHistogram expected{};
    for(uint64_t k=0;k<s;++k){
        const auto idx=uint64_t((static_cast<long double>(k)+0.5L)*n/s);
        const unsigned r=pixels[4*idx],g=pixels[4*idx+1],b=pixels[4*idx+2];
        const unsigned y=unsigned((54*r+183*g+19*b+128)/256);
        expected.red[r/4]++;expected.green[g/4]++;expected.blue[b/4]++;expected.luma[y/4]++;
        expected.samples++;
        if(r<=5&&g<=5&&b<=5)expected.near_black++;
        if(r>=250&&g>=250&&b>=250)expected.near_white++;
        if(r>=250||g>=250||b>=250)expected.any_high_channel++;
    }
    check(std::equal(got.red,got.red+64,expected.red));check(std::equal(got.green,got.green+64,expected.green));
    check(std::equal(got.blue,got.blue+64,expected.blue));check(std::equal(got.luma,got.luma+64,expected.luma));
    check(got.samples==expected.samples&&got.near_black==expected.near_black&&got.near_white==expected.near_white&&got.any_high_channel==expected.any_high_channel);
}
}
int main(){
    std::vector<uint8_t> wedge={0,0,0,255,255,255,255,255,255,0,0,255,0,255,0,255};
    verify(wedge,2,2,4);verify(wedge,2,2,2);verify(wedge,2,2,1);
    std::vector<uint8_t> frame(4*6000*4000);
    for(size_t i=0;i<frame.size()/4;++i){frame[4*i]=i%251;frame[4*i+1]=(i*7)%255;frame[4*i+2]=(i*13)%255;frame[4*i+3]=255;}
    verify(frame,6000,4000,2'000'000);
    ARDisplayHistogram stats{};
    check(ar_display_histogram(frame.data(),frame.size()-1,6000,4000,2'000'000,&stats)!=0&&stats.samples==0);
    std::vector<double> ms;
    for(int i=0;i<7;++i){
        const auto t=std::chrono::steady_clock::now();
        check(ar_display_histogram(frame.data(),frame.size(),6000,4000,2'000'000,&stats)==0);
        ms.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count());
    }
    std::sort(ms.begin(),ms.end());
    std::cout<<"PASS actual 64-bin RGB/luma exact and bounded samples, invalid geometry; 24MP / 2M sampled median "<<ms[3]<<" ms (host only)\n";
}
