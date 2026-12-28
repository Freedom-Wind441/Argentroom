// SPDX-License-Identifier: GPL-3.0-only
// Actual Vulkan backend and allocation coordinator, test-only capability clamp.
#include "gpu/heap_budget.h"
#include "gpu/vulkan_compute.h"
#include "runtime/memory_budget.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
using spk::gpu::HeapBudgetDecision;
using spk::gpu::driver_heap_budget_decision;
static_assert(driver_heap_budget_decision(1024,0,0,0,1)==HeapBudgetDecision::unavailable);
static_assert(driver_heap_budget_decision(1024,1025,0,0,1)==HeapBudgetDecision::unavailable);
static_assert(driver_heap_budget_decision(1024,1024,512,256,512)==HeapBudgetDecision::allow);
static_assert(driver_heap_budget_decision(1024,1024,512,256,513)==HeapBudgetDecision::deny);
// A stale estimate less than known live allocations is not treated as free budget.
static_assert(driver_heap_budget_decision(1024,1024,128,512,512)==HeapBudgetDecision::allow);
static_assert(driver_heap_budget_decision(1024,1024,128,512,513)==HeapBudgetDecision::deny);
static_assert(driver_heap_budget_decision(1024,512,1024,0,1)==HeapBudgetDecision::deny);
static_assert(driver_heap_budget_decision(UINT64_MAX,UINT64_MAX,UINT64_MAX-4,0,4)==HeapBudgetDecision::allow);
static_assert(driver_heap_budget_decision(UINT64_MAX,UINT64_MAX,UINT64_MAX-4,0,5)==HeapBudgetDecision::deny);

namespace {
void need(bool yes, const char* msg) { if (!yes) { std::fprintf(stderr, "FAIL %s\n",msg); std::exit(1); } }
uint64_t coordinator_bytes() {
    const auto s=spk::memory::process_memory_budget().snapshot();
    return s.domains[static_cast<size_t>(spk::memory::MemoryDomain::GpuHost)].current_bytes+
        s.domains[static_cast<size_t>(spk::memory::MemoryDomain::GpuDevice)].current_bytes;
}
spk::gpu::DriverHeapTestState proof(const char* tag) {
    const auto p=spk::gpu::test_driver_heap_state();
    std::printf("%s actual_valid_heaps=%u queries=%llu denials=%llu exact_own=%llu coordinator=%llu\n",
        tag,p.valid_heaps,(unsigned long long)p.queries,(unsigned long long)p.denials,
        (unsigned long long)p.own_bytes,(unsigned long long)coordinator_bytes());
    need(p.own_bytes==coordinator_bytes(),"each actual reservation charged to one physical heap exactly once");
    return p;
}
void release() {
    need(spk::gpu::release_resources(),"release all idle buffers");
    need(proof("released").own_bytes==0,"heap charges fully released");
}
}
int main() {
    using namespace spk::gpu;
    need(available(),"actual Vulkan ICD");
    std::printf("%s\n",device_info().c_str());
    const auto start=proof("start");
    need(start.queried&&start.valid_heaps>0,"real driver budget extension, not fake support");
    const int w=193,h=137; std::vector<double> raw(w*h*3);
    for(size_t i=0;i<raw.size();++i)raw[i]=.1+(i%23==0?2.:double(i%73)/200.);
    HalationScatterRequest r{};r.raw_rgb=raw.data();r.width=w;r.height=h;r.pixel_size_um=6.;
    r.scatter_amount=.6;r.scatter_spatial_scale=1.;r.halation_amount=.8;r.halation_spatial_scale=1.;
    r.halation_n_bounces=3;r.halation_bounce_decay=.5;r.halation_renormalize=true;
    for(int c=0;c<3;++c){r.scatter_core_um[c]=3.+c*12.;r.scatter_tail_um[c]=12.+c*5.;r.scatter_tail_weight[c]=.4;r.halation_strength[c]=.3/(c+1);r.halation_first_sigma_um[c]=12.+c*20.;}
    std::vector<double> whole(raw.size()), again(raw.size()), band(raw.size()); HalationScatterDiagnostics diag{};
    need(halation_scatter(r,whole.data(),&diag)&&diag.engaged,"default actual whole shader");
    const auto warm=proof("whole");need(warm.own_bytes>1024*1024&&warm.queries>start.queries,"large actual allocations queried");
    // A shrunken advisory budget does not evict a live warm buffer or require
    // its bytes twice: no new allocation, no additional check, exact output.
    set_test_driver_heap_limit(1);
    need(halation_scatter(r,again.data(),&diag)&&diag.engaged&&again==whole,"warm reuse at lower hint exact");
    const auto reused=proof("warm-clamp");need(reused.queries==warm.queries&&reused.own_bytes==warm.own_bytes,"no duplicate charge / query");
    release();
    std::fill(again.begin(),again.end(),-13.);
    need(!halation_scatter(r,again.data(),&diag)&&!diag.engaged&&
        std::all_of(again.begin(),again.end(),[](double x){return x==-13.;}),"new allocation denied before driver; no half output");
    const auto denied=proof("denied");need(denied.denials>reused.denials&&denied.own_bytes==0,"denial cleaned up");
    // Actual smaller band allocations selected by the existing retry route.
    set_test_driver_heap_limit(1024*1024);
    need(halation_scatter(r,band.data(),&diag)&&diag.engaged&&band==whole,"bounded GPU bands exact");
    const auto bounded=proof("bounded");need(bounded.own_bytes<=1024*1024&&bounded.denials>denied.denials&&diag.bands>1,"same-heap accumulated charge triggers actual smaller bands");
    std::printf("actual bounded bands=%u dispatches=%u\n",diag.bands,diag.dispatches);
    release();
    set_test_driver_heap_limit(1,true); // actual unavailable-query fallback, no synthetic support
    const auto off=proof("extension-fallback");
    need(!off.queried, "unavailable-query contract");
    need(halation_scatter(r,again.data(),&diag)&&diag.engaged&&again==whole,"extension unavailable original behavior exact");
    const auto fallback=proof("fallback-render");need(fallback.queries==off.queries&&fallback.own_bytes>1024*1024,"no driver checks if unavailable");
    release();
    set_test_driver_heap_limit(0);
    need(halation_scatter(r,again.data(),&diag)&&diag.engaged&&again==whole,"later healthy budget recovers exact");
    need(trim_idle_buffers(),"normal idle trim");need(proof("trimmed").own_bytes==0,"trim accounts every buffer");
    need(halation_scatter(r,again.data(),&diag)&&diag.engaged&&again==whole,"pipelines survive idle trim");
    release();
    // Force a real driver-budget denial because an unrelated warm scan holds
    // allocations on the same heap. The existing safe scoped-reclaim path
    // must free the other group (never the new halation buffers).
    const uint32_t npix=w*h;
    std::vector<float> cmy(npix*3), dye(81*3), icmf(81*3), scanA(npix*3), scanB(npix*3);
    for (size_t i=0;i<cmy.size();++i)cmy[i]=.2f+.6f*float(i%97)/97.f;
    for (size_t i=0;i<dye.size();++i){dye[i]=.3f+.01f*float(i%13);icmf[i]=.002f*float(1+i%7);}
    const float transform[9]={1,0,0,0,1,0,0,0,1};
    need(scan_spectral_linear(cmy.data(),scanA.data(),npix,dye.data(),icmf.data(),transform),"prior scan holds real buffers");
    const auto scanHeld=proof("scan-held");need(scanHeld.own_bytes>512*1024,"real scan reservation");
    const uint64_t reclaims=scoped_reclaim_count();
    set_test_driver_heap_limit(warm.own_bytes+32*1024);
    need(halation_scatter(r,again.data(),&diag)&&diag.engaged&&again==whole&&std::strcmp(diag.reason,"none")==0,"driver denial reclaims idle scan then real whole halation exact");
    need(scoped_reclaim_count()>reclaims&&proof("reclaimed-other").own_bytes<=warm.own_bytes+32*1024,"actual scoped reclaim triggered by driver limit");
    set_test_driver_heap_limit(0);
    need(scan_spectral_linear(cmy.data(),scanB.data(),npix,dye.data(),icmf.data(),transform)&&scanA==scanB,"evicted scan rebuilt exact");
    release();
    // A frame between resident passes is not an idle cache. A denial may not
    // reclaim it or publish partial halation; read the original resident plane.
    FrameDiagnostics fd{};need(frame_open(raw.data(),w,h,&fd)&&fd.engaged,"resident source upload");
    const auto resident=proof("resident-open");const uint64_t reclaimBefore=scoped_reclaim_count();
    set_test_driver_heap_limit(resident.own_bytes+1);
    std::fill(again.begin(),again.end(),-13.);
    need(!halation_scatter(r,again.data(),&diag)&&!diag.engaged&&frame_active(w,h),"denied resident pass leaves live frame open");
    need(scoped_reclaim_count()==reclaimBefore&&proof("resident-untouched").own_bytes==resident.own_bytes,"no active plane eviction");
    need(frame_close(again.data(),&fd)&&fd.engaged,"read still-live original resident frame");
    for(size_t i=0;i<raw.size();++i)need(again[i]==double(float(raw[i])),"resident source exact after refusal");
    set_test_driver_heap_limit(0);
    release();
    std::puts("driver heap budget: ALL OK");
}
