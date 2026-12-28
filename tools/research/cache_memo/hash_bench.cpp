// SPDX-License-Identifier: GPL-3.0-or-later
#include "runtime/memo_content_digest.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
using namespace spk::memo;
using Clock=std::chrono::steady_clock;
static volatile uint64_t consume;
int main(int ac,char**av){
    if(ac!=2)return 2;
    constexpr size_t count=1536ull*1024*3;
    std::ifstream f(av[1],std::ios::binary);
    std::vector<float> in(count);
    f.read(reinterpret_cast<char*>(in.data()),count*4);
    if(!f||f.peek()!=EOF)return 3;
    std::vector<double> rgb(in.begin(),in.end());
    const size_t bytes=rgb.size()*sizeof(double);
    auto calculate=[&]{
        const auto h=content(rgb.data(),bytes);
        Builder b(h);const int w=1536,hg=1024;
        b.fold(&w,sizeof(w));b.fold(&hg,sizeof(hg));b.text("kodak_portra_400");
        return b.finish();
    };
    const auto expected=calculate();std::vector<double> ms;
    for(int i=0;i<12;++i){
        const auto t=Clock::now();const auto got=calculate();
        ms.push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());
        assert(got==expected);consume=got.low;
    }
    std::sort(ms.begin(),ms.end());
    std::cout<<"full bytes="<<bytes<<" hash+params median_ms="<<(ms[5]+ms[6])/2
             <<" p90_ms="<<ms[10]<<" size="<<sizeof(Digest)<<'\n';
    // The complete content (not merely endpoints/dimensions) participates.
    auto* data=reinterpret_cast<unsigned char*>(rgb.data());
    for(auto pos:std::array<size_t,7>{0,1,63,bytes/2,bytes/2+1027,bytes-2,bytes-1}){
        const auto old=data[pos];data[pos]^=4;
        assert(!(calculate()==expected));
        data[pos]=old;assert(calculate()==expected);
    }
#ifdef SPK_RESEARCH_MEMO_XXH128
    Builder one(expected),two(expected);one.text("ab");one.text("c");
    two.text("a");two.text("bc");assert(!(one.finish()==two.finish()));
#endif
    std::atomic<bool> good{true};
    std::vector<std::thread> threads;
    for(int w=0;w<4;++w)threads.emplace_back([&]{for(int r=0;r<4;++r)if(!(calculate()==expected))good=false;});
    for(auto& t:threads)t.join();
    assert(good);
    std::cout<<"7 full-span mutations rejected, 16 concurrent key reproductions identical\n";
}
