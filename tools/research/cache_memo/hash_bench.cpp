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
    // Independent system libxxhash 0.8.3 on x86_64 produced these canonical
    // 128-bit digest answers for (i*37+11)&255. Exercise every byte offset,
    // including the deliberately nonaligned long-path tail and secret loads.
    const struct {size_t n;Digest expected;} known[]={
        {0,{0x6001c324468d497fULL,0x99aa06d3014798d8ULL}},
        {1,{0x4a4139caf4136257ULL,0x885f487031a56968ULL}},
        {3,{0x505118c313121c0eULL,0xd2f76a3b5388f28bULL}},
        {16,{0xaf8b52bc8abd84afULL,0x465d964535f22d7aULL}},
        {17,{0x261ec05370486e62ULL,0xe0b749d9e42a6e14ULL}},
        {64,{0xda39cd24c80e650aULL,0xed537e7017e31effULL}},
        {128,{0xfc7e5a4d38ed3773ULL,0xb0adb160b0d7e62eULL}},
        {129,{0xfd5fb995ce889f09ULL,0xca19d202aba3e00aULL}},
        {240,{0xe3382cc948003965ULL,0x60776a21568c1469ULL}},
        {241,{0x859dc8ab6dd85c7cULL,0x8fe4da37d29ec7b9ULL}},
        {255,{0xa7654c5988d34927ULL,0x99ffa1a29c6bfdcbULL}},
        {256,{0x2998c04a18028d12ULL,0xfd0449abda861768ULL}},
        {257,{0xb89b13a1cbd6d586ULL,0x6b4ced6a2a30ceefULL}},
        {1023,{0xf35d4c7d308f7a40ULL,0x3b5e9e39b9d449beULL}},
        {1024,{0x7df7f049c0c1ad73ULL,0x2e7aa1347147456ULL}},
        {1025,{0x29adcfcac5492652ULL,0xb845e98c00ea0dd1ULL}},
        {4097,{0xde067950c5c47138ULL,0xab8f47b50f90637dULL}},
    };
    alignas(64) std::array<unsigned char,4097+31> sample{};
    for(const auto& k:known)for(size_t offset=0;offset<32;++offset){
        for(size_t i=0;i<k.n;++i)sample[offset+i]=static_cast<unsigned char>(i*37+11);
        assert(content(sample.data()+offset,k.n)==k.expected);
    }
    std::cout<<"544 cross-architecture known digest answers at every alignment offset identical\n";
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
