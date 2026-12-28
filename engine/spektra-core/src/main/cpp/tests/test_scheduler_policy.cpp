// SPDX-License-Identifier: GPL-3.0-or-later
#include "kernels/cpu_topology_metrics.h"
#include "kernels/parallel.h"
#include "spektra.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#ifdef __linux__
#include <sys/resource.h>
#endif

namespace {
void check(bool ok,const char* why){if(!ok){std::fprintf(stderr,"%s\n",why);std::exit(1);}}
uint64_t run(int requested,std::atomic<int>& wrong,bool verify_restored=false){
    const spk::ParallelWorkerNiceScope scope(requested);
    std::vector<uint32_t> values(1<<18);
    spk::parallel_for(0,static_cast<int>(values.size()),[&](int lo,int hi){
        if(spk::parallel_worker_nice()!=requested)++wrong;
#if defined(__linux__)
        if(verify_restored&&getpriority(PRIO_PROCESS,0)>0)++wrong;
#endif
        for(int i=lo;i<hi;++i){
            uint32_t x=static_cast<uint32_t>(i);
            for(int k=0;k<50;++k)x=(x*1664525u+1013904223u)^(x>>11);
            values[i]=x;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    });
    uint64_t digest=1469598103934665603ULL;
    for(uint32_t x:values){digest^=x;digest*=1099511628211ULL;}
    return digest;
}
}
int main(){
    using spk::cpu::parse_online_ids;
    check(parse_online_ids("0-3,8,11-12\n",16)==std::vector<int>({0,1,2,3,8,11,12}),"sparse IDs");
    for(auto malformed:{"-1","0-2,2","9-3","0,","0,16","21474836480","0,,1","0-","01x"})
        check(parse_online_ids(malformed,16).empty(),"malformed IDs accepted");

    // Same max frequencies can describe different microarchitectures;
    // capacity is a distinct scheduler quantity, not kHz.
    spk::cpu::Metrics m{{0,2,4,8,10},{2000,2500,2800,3000,3300},{256,590,890,960,1024}};
    bool eas=false;
    check(spk::cpu::big_ids(m,.72,eas)==std::vector<int>({4,8,10})&&eas,"complete EAS");
    m.capacity[2]=0;
    check(spk::cpu::big_ids(m,.72,eas)==std::vector<int>({2,4,8,10})&&!eas,"complete kHz fallback");
    m.freq[3]=0;
    check(spk::cpu::big_ids(m,.72,eas).empty(),"no partial/mixed classification");

    setenv("SPK_NUM_THREADS","4",1);
    spk::parallel_set_pool(1);spk::parallel_set_chunks_per_worker(8);
    std::atomic<int> wrong{0};
#if defined(__linux__)
    if(getpriority(PRIO_PROCESS,0)==0){
        // Lower the priority of this disposable test owner only. It must
        // not initialize a persistent pool that would inherit its nice=10.
        std::thread demoted([&](){
            if(setpriority(PRIO_PROCESS,0,10)==0){
                check(spk::parallel_pool_workers()==0,"demoted owner initialized pool");
                // In this one fork/join fallback child threads are short-lived.
                const spk::ParallelWorkerNiceScope scope(10);
                std::atomic<int> items{0};
                spk::parallel_for(0,65536,[&](int l,int h){items+=h-l;});
                check(items==65536,"demoted fallback incomplete");
                check(getpriority(PRIO_PROCESS,0)==10,"caller priority changed");
            }
        });
        demoted.join();
    }
#endif
    check(spk::parallel_worker_nice()==0,"unscoped policy changed");
    const bool normal=
#ifdef __linux__
        getpriority(PRIO_PROCESS,0)==0;
#else
        false;
#endif
    const auto before=run(0,wrong,normal);
    check(spk::parallel_worker_nice()==0,"scope did not restore policy");
    const int workers=spk::parallel_pool_workers();
    check(workers>0,"normal owner lost real persistent pool");
    const auto exporting=run(10,wrong);
    for(int i=0;i<5;++i)check(run(0,wrong,normal)==before,"post-export wrong bytes");
    std::atomic<uint64_t> a{0},b{0};
    std::thread left([&]{a=run(10,wrong);});
    std::thread right([&]{b=run(0,wrong,normal);});
    left.join();right.join();
    check(a==before&&b==before&&exporting==before,"concurrent output changed");
    check(wrong==0,"worker priority/policy leaked or was permanently demoted");
    const auto t=spk::parallel_cpu_topology();
    long long old_abi[4]={}, full_abi[6]={};
    check(spk_cpu_topology(old_abi,4)==4&&spk_cpu_topology(full_abi,6)==6,"topology ABI changed");
    for(int i=0;i<4;++i)check(old_abi[i]==full_abi[i],"legacy four fields changed");
    check(full_abi[4]==t.allowed_cores&&full_abi[5]==t.capacity_method,"topology evidence inconsistent");
    std::printf("PASS scheduler policy, digest=%llu pool=%d online=%d allowed=%d method=%d big=%d\n",
        static_cast<unsigned long long>(before),workers,t.cores,t.allowed_cores,t.capacity_method,t.big_cores);
}
