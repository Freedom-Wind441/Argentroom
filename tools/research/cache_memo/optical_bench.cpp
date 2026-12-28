// SPDX-License-Identifier: GPL-3.0-or-later
#include "spektra.h"
#include "runtime/memory_budget.h"
#include <algorithm>
#include <atomic>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
extern uint64_t spk_test_film_cache_hits(spk_engine*);
extern uint64_t spk_test_scan_film_cache_hits(spk_engine*);
extern uint64_t spk_test_print_density_cache_hits(spk_engine*);
extern uint64_t spk_test_film_cache_misses(spk_engine*);
extern uint64_t spk_test_scan_film_cache_misses(spk_engine*);
using Clock=std::chrono::steady_clock;
using Engine=std::unique_ptr<spk_engine,decltype(&spk_engine_destroy)>;
static Engine engine(const char* a){spk_engine* e=nullptr;assert(spk_engine_create(a,&e)==SPK_OK);return Engine(e,spk_engine_destroy);}
static std::vector<float> render(spk_engine* e,const spk_image& in,const spk_params& p){
    spk_image out{};
    assert(spk_simulate_preview(e,&in,&p,&out)==SPK_OK&&out.data&&out.width>0&&out.height>0);
    auto n=size_t(out.width)*out.height*3;std::vector<float> v(out.data,out.data+n);
    spk_image_free(&out);return v;
}
static bool same(const std::vector<float>& a,const std::vector<float>& b){
    return a.size()==b.size()&&!std::memcmp(a.data(),b.data(),a.size()*4);
}
static void save(const std::string& p,const std::vector<float>& v){
    std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(v.data()),v.size()*4);assert(f.good());
}
int main(int ac,char**av){
    // assets, real DNG crop, output prefix or "-", measured warm reps
    if(ac!=5)return 2;
    constexpr int W=1536,H=1024;
    std::vector<float> pixels(size_t(W)*H*3);
    std::ifstream f(av[2],std::ios::binary);f.read(reinterpret_cast<char*>(pixels.data()),pixels.size()*4);
    assert(f&&f.peek()==EOF);
    auto& budget=spk::memory::process_memory_budget();
    budget.set_limit_bytes(UINT64_MAX);
    const std::string prefix=av[3];int reps=std::stoi(av[4]);assert(reps>=3);
    const spk_image in{pixels.data(),W,H,SPK_CS_PROPHOTO};
    for(int size:{640,1536})for(int route:{0,1}){
        auto e=engine(av[1]);spk_params p;spk_default_params(&p);
        p.film_profile=route?"fujifilm_velvia_100":"kodak_portra_400";
        p.print_profile="kodak_portra_endura";
        p.grain_active=p.halation_active=p.glare_active=p.print_glare_active=p.auto_exposure=0;
        p.dir_diffusion_size_um=p.lens_blur_um=p.scanner_lens_blur=p.scanner_unsharp[1]=0;
        p.camera_diffusion_active=p.enlarger_diffusion_active=p.gpu_preview=p.gpu_export=0;
        p.scan_film=route;p.preview_max_size=size;
        p.output_color_space=SPK_CS_SRGB;
        auto s=render(e.get(),in,p);
        p.output_color_space=SPK_CS_ADOBE_RGB;
        auto a=render(e.get(),in,p);
        assert(!same(s,a));
        if(prefix!="-"){save(prefix+"-"+std::to_string(size)+"-"+std::to_string(route)+"-srgb.f32",s);
            save(prefix+"-"+std::to_string(size)+"-"+std::to_string(route)+"-adobe.f32",a);}
        const auto h0=route?spk_test_scan_film_cache_hits(e.get()):spk_test_film_cache_hits(e.get());
        const auto pd0=spk_test_print_density_cache_hits(e.get());
        std::vector<double> times;
        for(int r=0;r<reps;++r){
            p.output_color_space=r%2?SPK_CS_ADOBE_RGB:SPK_CS_SRGB;
            const auto t=Clock::now();auto out=render(e.get(),in,p);
            times.push_back(std::chrono::duration<double,std::milli>(Clock::now()-t).count());
            assert(same(out,r%2?a:s));
        }
        const auto hits=(route?spk_test_scan_film_cache_hits(e.get()):spk_test_film_cache_hits(e.get()))-h0;
        const auto pd=spk_test_print_density_cache_hits(e.get())-pd0;
        assert(hits==uint64_t(reps));
        if(!route)assert(pd==uint64_t(reps));
        std::sort(times.begin(),times.end());
        std::cout<<"warm edge="<<size<<" route="<<(route?"scan":"print")<<" hits="<<hits<<" pd="<<pd<<" median="<<times[times.size()/2]<<" all=";
        for(auto t:times)std::cout<<t<<',';
        std::cout<<'\n';
        // Same geometry/address across a *real* content revision. Must miss
        // film memo, and match a clean engine rather than stale output.
        const size_t pos=pixels.size()/2+997;
        const float old=pixels[pos];pixels[pos]=old+0.25f;
        p.output_color_space=SPK_CS_SRGB;
        const auto m0=route?spk_test_scan_film_cache_misses(e.get()):spk_test_film_cache_misses(e.get());
        const auto changed=render(e.get(),in,p);
        auto cold=engine(av[1]);const auto exact=render(cold.get(),in,p);
        const auto misses=(route?spk_test_scan_film_cache_misses(e.get()):spk_test_film_cache_misses(e.get()))-m0;
        // The proxy's bilinear source sampling may not see a one-pixel change at edge640.
        if(size==1536){assert(misses>=1);assert(!same(s,changed));}
        assert(same(changed,exact));
        pixels[pos]=old;
        auto restored=render(e.get(),in,p);assert(same(s,restored));
        std::cout<<"source-revision edge="<<size<<" route="<<route<<" cache_misses="<<misses<<" fresh_equal=1 restored_equal=1\n";
    }
}
