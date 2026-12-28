// SPDX-License-Identifier: GPL-3.0-or-later
#include "kernels/parallel.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>
#ifdef __linux__
#include <sched.h>
#include <sys/resource.h>
#endif
namespace {
using Clock=std::chrono::steady_clock;
void check(bool good,const char* label){if(!good){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}}
long number(const char* field){
    std::ifstream f("/proc/self/status");std::string line;
    while(std::getline(f,line))if(line.rfind(field,0)==0){
        std::istringstream in(line.substr(std::char_traits<char>::length(field)));long n=-1;in>>n;return n;
    }
    return -1;
}
void report(const char* stage,double ms){
    const int workers=spk::parallel_pool_workers();
    std::printf("%s workers=%d threads=%ld vms_kib=%ld rss_kib=%ld ms=%.3f\n",
        stage,workers,number("Threads:"),number("VmSize:"),number("VmRSS:"),ms);
}
struct Frame{
    std::vector<uint32_t> values=std::vector<uint32_t>(1<<18);
    std::atomic<int> chunks{0};
    std::atomic<int> active{0};
    std::atomic<int> max_active{0};
    std::atomic<int> pool_chunks{0};
    uint64_t digest()const{
        uint64_t d=1469598103934665603ULL;
        for(auto v:values){d^=v;d*=1099511628211ULL;}
        return d;
    }
};
uint64_t render(int threads,Frame& frame,bool pause=false,std::atomic<int>* admitted=nullptr){
    spk::detail::parallel_dispatch(0,static_cast<int>(frame.values.size()),threads,[&](int lo,int hi){
        if(spk::detail::pool_worker_thread())++frame.pool_chunks;
        if(admitted&&lo==0){++*admitted;while(*admitted<2)std::this_thread::yield();}
        int n=++frame.active;int old=frame.max_active.load();
        while(old<n&&!frame.max_active.compare_exchange_weak(old,n)){}
        for(int i=lo;i<hi;++i){
            uint32_t v=static_cast<uint32_t>(i);
            for(int k=0;k<90;++k)v=(v*1664525u+1013904223u)^(v>>11);
            frame.values[i]=v;
        }
        if(pause)std::this_thread::sleep_for(std::chrono::milliseconds(2));
        --frame.active;++frame.chunks;
    });
    check(frame.max_active<=threads,"task concurrency cap");
    return frame.digest();
}
template<class F>double timed(F f){auto start=Clock::now();f();return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
}
int main(int argc,char** argv){
    const bool lazy=argc<2||std::string(argv[1])!="baseline";
    spk::parallel_set_pool(1);spk::parallel_set_big_cores(0);spk::parallel_set_chunks_per_worker(8);
    const int capacity=std::min(63,std::max(0,static_cast<int>(std::thread::hardware_concurrency())-1));
    check(capacity>=2,"test needs >=3 logical CPUs");
    const long startup_threads=number("Threads:");
    double elapsed=timed([&]{int n=spk::parallel_pool_workers();check(n==(lazy?0:capacity),"diagnostic pool size");});
    report("diagnostic",elapsed);
    if(lazy)check(number("Threads:")==startup_threads,"diagnostic created worker");
    Frame serial;
    for(size_t i=0;i<serial.values.size();++i){
        uint32_t v=static_cast<uint32_t>(i);
        for(int k=0;k<90;++k)v=(v*1664525u+1013904223u)^(v>>11);
        serial.values[i]=v;
    }
    const auto expected=serial.digest();
    Frame small;
    elapsed=timed([&]{check(render(2,small,true)==expected,"small work parity");});
    check(small.pool_chunks>0,"small dispatch never used real pool");
    report("two-thread",elapsed);
    const int initial=spk::parallel_pool_workers();
    check(initial==(lazy?1:capacity),"first demand wrong");
#if defined(__linux__)
    // No privilege acquisition. An unsafe disposable owner must remain at its
    // actual inherited priority and cannot grow the persistent worker pool.
    std::thread demoted([&]{
        check(setpriority(PRIO_PROCESS,0,10)==0,"demote test thread");
        Frame f;
        check(render(3,f,true)==expected,"demoted fork/join parity");
        check(getpriority(PRIO_PROCESS,0)==10,"demoted owner priority changed");
        check(spk::parallel_pool_workers()==initial,"demoted owner expanded persistent pool");
    });
    demoted.join();
#endif
    // A pinned developer owner likewise cannot birth persistent workers with
    // a restricted mask that otherwise cannot be restored in future renders.
    spk::parallel_set_big_cores(1);
    Frame pinned;check(render(3,pinned,true)==expected,"developer pin work parity");
    check(spk::parallel_pool_workers()==initial,"developer pin expanded pool");
    spk::parallel_set_big_cores(0);
    // Two independently live jobs can borrow their combined worker demand.
    std::atomic<int> ready{0},admitted{0};
    Frame a,b;
    std::atomic<uint64_t> da{0},db{0};
    elapsed=timed([&]{
        std::thread left([&]{++ready;while(ready<2)std::this_thread::yield();da=render(2,a,true,&admitted);});
        std::thread right([&]{++ready;while(ready<2)std::this_thread::yield();db=render(2,b,true,&admitted);});
        left.join();right.join();
    });
    check(da==expected&&db==expected,"concurrent output parity");
    check(spk::parallel_pool_workers()==(lazy?2:capacity),"combined active demand wrong");
    report("two concurrent two-thread",elapsed);
    // Later foreground/full-capacity work can expand to the old limit.
    Frame full;
    elapsed=timed([&]{check(render(capacity+1,full,true)==expected,"grown work parity");});
    check(spk::parallel_pool_workers()==capacity,"full demand not admitted");
    report("full",elapsed);
    std::printf("PASS lazy worker birth; digest=%llu\n",static_cast<unsigned long long>(expected));
}
