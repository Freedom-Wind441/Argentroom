// SPDX-License-Identifier: GPL-3.0-only
#include "kernels/fast_blur.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>
namespace spk::fast { void original_fast_gauss_plane(float*, int, int, double); }

int main() {
    using namespace spk::fast;
    using Clock = std::chrono::steady_clock;
    int count = 0;
    for (int w : {1, 2, 33, 257, 1921, 4096}) {
        const int h = w == 4096 ? 3072 : w / 3 + 1;
        const size_t n = size_t(w) * h;
        std::vector<float> input(n);
        for (size_t i = 0; i < n; ++i)
            input[i] = float(((i * 2654435761u) >> 12) % 10007) / 4096.f - 0.3f;
        for (double sigma : {0., 0.05, 0.9, 3.99, 4., 4.25, 8., 64.}) {
            const bool bench = w == 4096 && (sigma == 0.9 || sigma == 8.);
            std::vector<double> times[2];
            for (int trial = 0; trial < (bench ? 12 : 1); ++trial) {
                std::unique_ptr<float[]> planes[2];
                for (int j = 0; j < 2; ++j) {
                    int k = (trial + j) % 2;
                    auto& p = planes[k];
                    p.reset(new float[n]);
                    std::copy(input.begin(), input.end(), p.get());
                    const auto start = Clock::now();
                    if (k) fast_gauss_owned(p, w, h, sigma);
                    else original_fast_gauss_plane(p.get(), w, h, sigma);
                    if (trial) times[k].push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
                }
                if (std::memcmp(planes[0].get(), planes[1].get(), n * sizeof(float))) {
                    std::fprintf(stderr, "Mismatch: %d x %d, sigma %.3f\n", w, h, sigma);
                    return 1;
                }
                ++count;
            }
            if (bench) {
                for (auto& t : times) std::sort(t.begin(), t.end());
                std::printf("%dx%d sigma %.2f median of 11 (ms) base %.3f owned %.3f\n",
                            w, h, sigma, times[0][5], times[1][5]);
            }
        }
    }
    std::printf("%d byte-identical plane pairs\n", count);
}
