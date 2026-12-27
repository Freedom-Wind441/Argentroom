// Immutable film and print density leases: cache budget, eviction, and same-
// engine concurrent render correctness. No public ABI changes.
#include "spektra.h"
#include "runtime/memory_budget.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

extern uint64_t spk_test_film_cache_hits(spk_engine*);
extern uint64_t spk_test_scan_film_cache_hits(spk_engine*);
extern uint64_t spk_test_print_density_cache_hits(spk_engine*);

namespace {
using Engine = std::unique_ptr<spk_engine, decltype(&spk_engine_destroy)>;
Engine create(const char* assets) {
    spk_engine* engine = nullptr;
    if (spk_engine_create(assets, &engine) != SPK_OK) engine = nullptr;
    return Engine(engine, &spk_engine_destroy);
}
struct Case {
    int width, height;
    std::vector<float> pixels;
    spk_params params{};
    std::vector<float> expected;
    Case(int w, int h, int seed, bool scan, int space) : width(w), height(h),
        pixels(size_t(w) * h * 3) {
        for (size_t i = 0; i < pixels.size(); ++i)
            pixels[i] = float((i * 73 + seed * 17) % 1021) / 1021.0f;
        spk_default_params(&params);
        params.film_profile = scan ? "fujifilm_velvia_100" : "kodak_portra_400";
        params.print_profile = "kodak_portra_endura";
        params.grain_active = params.halation_active = params.auto_exposure = 0;
        params.glare_active = params.print_glare_active = 0;
        params.dir_diffusion_size_um = params.lens_blur_um = 0;
        params.camera_diffusion_active = params.enlarger_diffusion_active = 0;
        params.scanner_lens_blur = params.scanner_unsharp[1] = 0;
        params.gpu_preview = params.gpu_export = 0;
        params.scan_film = scan;
        params.output_color_space = static_cast<decltype(params.output_color_space)>(space);
    }
    bool render(spk_engine* eng, std::vector<float>& result) const {
        // Same immutable bytes for the duration of each request; never mutate
        // source storage during render. A second case tests changed content
        // even at the same size, and another tests changed geometry.
        spk_image in{const_cast<float*>(pixels.data()), width, height, SPK_CS_PROPHOTO};
        spk_image out{};
        const auto status = spk_simulate_preview(eng, &in, &params, &out);
        bool ok = status == SPK_OK && out.width == width && out.height == height && out.data;
        if (ok) result.assign(out.data, out.data + pixels.size());
        spk_image_free(&out);
        return ok;
    }
    bool matches(spk_engine* eng) const {
        std::vector<float> result;
        return render(eng, result) && result.size() == expected.size() &&
            std::memcmp(result.data(), expected.data(), result.size() * sizeof(float)) == 0;
    }
};
}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    auto& budget = spk::memory::process_memory_budget();
    const auto old_limit = budget.limit_bytes();
    const auto domain = static_cast<size_t>(spk::memory::MemoryDomain::Cache);
    const uint64_t initial = budget.snapshot().domains[domain].current_bytes;
    budget.set_limit_bytes(std::numeric_limits<uint64_t>::max());
    std::array<Case, 4> cases = {
        Case(95,63,1,false,SPK_CS_SRGB), Case(95,63,1,false,SPK_CS_ADOBE_RGB),
        Case(95,63,2,false,SPK_CS_SRGB), Case(79,47,3,true,SPK_CS_SRGB)
    };
    for (auto& c : cases) {
        auto cold = create(argv[1]);
        if (!cold || !c.render(cold.get(), c.expected)) return 3;
    }
    auto shared = create(argv[1]);
    if (!shared) return 3;
    bool ok = true;
    for (int i : {0,1,0,3,3}) ok = cases[i].matches(shared.get()) && ok;
    const bool hit = spk_test_film_cache_hits(shared.get()) > 0 &&
                     spk_test_print_density_cache_hits(shared.get()) > 0 &&
                     spk_test_scan_film_cache_hits(shared.get()) > 0;
    const uint64_t committed = budget.snapshot().domains[domain].current_bytes;
    // Concurrent reader leases survive replacement by other content or shape.
    std::atomic<bool> start{false}, concurrent_ok{true};
    std::array<std::thread, 3> threads;
    for (int worker=0; worker<3; ++worker) {
        threads[worker]=std::thread([&,worker]{
            while (!start.load(std::memory_order_acquire)) std::this_thread::yield();
            for (int i=0;i<6;++i) if (!cases[(i+worker)%cases.size()].matches(shared.get()))
                concurrent_ok.store(false);
        });
    }
    start.store(true,std::memory_order_release);
    for(auto& thread:threads) thread.join();
    // Cancel a request; the next render must still be correct.
    spk_image in{cases[0].pixels.data(),95,63,SPK_CS_PROPHOTO}, cancelled{};
    const auto cancel_status=spk_simulate_preview_cancellable(shared.get(), &in,
        &cases[0].params, &cancelled, [](void*)->int{return 1;}, nullptr);
    const bool cancel_ok=cancel_status==SPK_ERR_CANCELLED && !cancelled.data &&
        cases[0].matches(shared.get());
    spk_image_free(&cancelled);
    shared.reset();
    const bool released=budget.snapshot().domains[domain].current_bytes==initial;
    // Denied memo admission must not deny essential render allocation or change
    // the output, and repeated requests remain uncached.
    budget.set_limit_bytes(1);
    auto denied=create(argv[1]);
    bool fallback=bool(denied);
    if(denied) for(int i:{0,1,2,3,0}) fallback=cases[i].matches(denied.get())&&fallback;
    if(denied) fallback=fallback && !spk_test_film_cache_hits(denied.get()) &&
        !spk_test_print_density_cache_hits(denied.get()) && !spk_test_scan_film_cache_hits(denied.get());
    denied.reset();
    const bool final_released=budget.snapshot().domains[domain].current_bytes==initial;
    budget.set_limit_bytes(old_limit);
    std::printf("warm=%d all_three_slots_hit=%d cache_bytes=%llu concurrent_18=%d cancel=%d released=%d denied_5_exact=%d final_released=%d\n",
        ok,hit,(unsigned long long)(committed-initial),concurrent_ok.load(),
        cancel_ok,released,fallback,final_released);
    return ok && hit && committed>initial && concurrent_ok && cancel_ok && released &&
        fallback && final_released ? 0 : 1;
}
