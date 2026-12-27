// SPDX-FileCopyrightText: 2026 Argentroom Android contributors
// SPDX-License-Identifier: GPL-3.0-only
// Dual host / Apple smoke test derived from gpu/tests/test_pointwise_chain.cpp.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

#include "gpu/tests/pointwise_chain_oracle.h"
#include "gpu/vulkan_compute.h"
#include "Chain.metal"
#ifdef APPLE_PROBE
#include "Apple.inc"
#endif
int main(){ using namespace spk::gpu;
#ifdef APPLE_PROBE
    @autoreleasepool {
      id<MTLDevice> device=MTLCreateSystemDefaultDevice();
      if(!device){fprintf(stderr,"METAL_RUNTIME_UNAVAILABLE: no MTLDevice on this macOS host\n");return 77;}
      printf("METAL_DEVICE=%s unified=%d\n",device.name.UTF8String,int(device.hasUnifiedMemory));
    }
#endif
    constexpr uint32_t pixels = 257;
    constexpr uint32_t curvePoints = 5;
    std::vector<float> input(static_cast<size_t>(pixels) * 3u);
    for (uint32_t pixel = 0; pixel < pixels; ++pixel) {
        const float t = static_cast<float>(pixel) / static_cast<float>(pixels - 1u);
        input[pixel * 3u] = 0.03f + 1.17f * t;
        input[pixel * 3u + 1u] = 0.82f - 0.54f * t;
        input[pixel * 3u + 2u] =
            0.11f + 0.43f * static_cast<float>((pixel * 37u) % pixels) /
                        static_cast<float>(pixels - 1u);
    }
    const float tc[12] = {
        0.13f, 0.21f, 0.34f, 0.55f, 0.09f, 0.27f,
        0.18f, 0.63f, 0.41f, 0.77f, 0.46f, 0.12f,
    };
    const float developAxis[curvePoints * 3] = {
        -8.0f, -7.4f, -6.8f, -3.5f, -3.0f, -2.4f, -1.0f, -0.4f, 0.1f,
        0.8f,  1.3f,  1.9f,  4.0f,  4.6f,  5.2f,
    };
    const float developCurve[curvePoints * 3] = {
        0.03f, 0.07f, 0.12f, 0.19f, 0.25f, 0.31f, 0.52f, 0.61f, 0.73f,
        1.08f, 1.21f, 1.37f, 1.92f, 2.13f, 2.36f,
    };
    const float dirAxis[curvePoints * 3] = {
        -7.7f, -7.0f, -6.4f, -3.2f, -2.7f, -2.0f, -0.8f, -0.2f, 0.4f,
        1.0f,  1.6f,  2.2f,  4.3f,  4.9f,  5.6f,
    };
    const float dirCurve[curvePoints * 3] = {
        0.02f, 0.05f, 0.09f, 0.16f, 0.22f, 0.29f, 0.48f, 0.58f, 0.69f,
        1.02f, 1.18f, 1.32f, 1.85f, 2.06f, 2.29f,
    };
    const float paperAxis[curvePoints * 3] = {
        -6.9f, -6.3f, -5.8f, -3.0f, -2.5f, -1.9f, -0.7f, -0.1f, 0.5f,
        1.1f,  1.7f,  2.4f,  4.6f,  5.1f,  5.8f,
    };
    const float paperCurve[curvePoints * 3] = {
        0.04f, 0.08f, 0.13f, 0.21f, 0.27f, 0.34f, 0.56f, 0.66f, 0.78f,
        1.12f, 1.28f, 1.45f, 2.01f, 2.24f, 2.49f,
    };
    std::vector<float> dye(81u * 3u);
    std::vector<float> scanDye(81u * 3u);
    std::vector<float> printResponse(81u * 3u);
    std::vector<float> scanResponse(81u * 3u);
    for (size_t band = 0; band < 81; ++band) {
        const float t = static_cast<float>(band + 1u) / 81.0f;
        dye[band * 3u] = 0.002f + 0.006f * t;
        dye[band * 3u + 1u] = 0.003f + 0.004f * t * t;
        dye[band * 3u + 2u] = 0.0015f + 0.007f * (1.0f - t);
        scanDye[band * 3u] = 0.004f + 0.003f * (1.0f - t);
        scanDye[band * 3u + 1u] = 0.001f + 0.008f * t * t;
        scanDye[band * 3u + 2u] = 0.0025f + 0.005f * t;
        printResponse[band * 3u] = (0.60f + 0.40f * t) / 81.0f;
        printResponse[band * 3u + 1u] = (0.72f - 0.31f * t) / 81.0f;
        printResponse[band * 3u + 2u] = (0.48f + 0.23f * t * t) / 81.0f;
        scanResponse[band * 3u] = (0.51f + 0.36f * t) / 81.0f;
        scanResponse[band * 3u + 1u] = (0.79f - 0.27f * t) / 81.0f;
        scanResponse[band * 3u + 2u] = (0.43f + 0.29f * t * t) / 81.0f;
    }

    PointwiseChainRequest request{};
    request.input_rgb = input.data();
    request.input_component_count = input.size();
    request.pixel_count = pixels;
    request.static_table_key = UINT64_C(0x1480000000000002);
    request.film.tc_lut = {tc, 12};
    request.film.tc_edge = 2;
    request.film.develop_axis = {developAxis, curvePoints * 3u};
    request.film.develop_curve = {developCurve, curvePoints * 3u};
    request.film.dir_axis = {dirAxis, curvePoints * 3u};
    request.film.dir_curve = {dirCurve, curvePoints * 3u};
    request.film.curve_points = curvePoints;
    request.film.exposure_multiplier = 0.83f;
    request.film.coupler_shift = 0.17f;
    const float couplerMatrix[9] = {
        0.041f, 0.012f, 0.007f, 0.009f, 0.053f,
        0.015f, 0.004f, 0.018f, 0.047f,
    };
    std::memcpy(request.film.coupler_matrix, couplerMatrix, sizeof(couplerMatrix));
    request.print.dye = {dye.data(), dye.size()};
    request.print.illuminant_sensitivity = {printResponse.data(), printResponse.size()};
    request.print.paper_axis = {paperAxis, curvePoints * 3u};
    request.print.paper_curve = {paperCurve, curvePoints * 3u};
    request.print.curve_points = curvePoints;
    request.print.midgray = 0.91f;
    request.print.exposure_multiplier = 1.13f;
    request.print.preflash[0] = 0.011f;
    request.print.preflash[1] = 0.023f;
    request.print.preflash[2] = 0.006f;
    request.scan.dye = {scanDye.data(), scanDye.size()};
    request.scan.illuminant_cmf = {scanResponse.data(), scanResponse.size()};
    const float xyzToRgb[9] = {
        1.07f, 0.08f, 0.02f, 0.04f, 0.92f,
        0.07f, 0.03f, 0.11f, 0.79f,
    };
    std::memcpy(request.scan.xyz_to_rgb, xyzToRgb, sizeof(xyzToRgb));

    Push0 f{pixels,0,0,2,5,request.film.exposure_multiplier, request.film.coupler_shift,{}};
    memcpy(f.m,couplerMatrix,sizeof couplerMatrix);
    Push1 q{pixels,0,0,5,request.print.midgray, request.print.exposure_multiplier,request.print.preflash[0],request.print.preflash[1],request.print.preflash[2]};
    Push2 s{pixels,0,0,{}};
    for(int j=0;j<3;j++)memcpy(s.m+j*4,xyzToRgb+j*3,12);
    for(int run=0;run<2;run++){
      if(run){input[0]=NAN;input[1]=INFINITY;input[2]=-INFINITY;input[3]=-2;input[4]=19;input[5]=0;}
      vector<double> ref(input.size());
      test::render_pointwise_chain_f64(request,ref.data());
#ifdef APPLE_PROBE
      if(!appleTest(request,f,q,s,ref.data()))return 2;
#endif
      vector<float> full(input.size()),chunk(input.size());
      for(unsigned step:{pixels,61u}){
        auto &result=step==pixels?full:chunk;
        vector<float> a(step*3),b(step*3);
        for(unsigned start=0;start<pixels;start+=step){
          unsigned n=min(step,pixels-start);
          f.npix=q.npix=s.npix=n;
          for(unsigned i=0;i<n+7;i++)ar_filming(input.data()+3*start,a.data(),tc,developAxis,developCurve,dirAxis,dirCurve,f,i);
          for(unsigned i=0;i<n+7;i++)ar_printing(a.data(),b.data(),dye.data(),printResponse.data(),paperAxis,paperCurve,q,i);
          for(unsigned i=0;i<n+7;i++)ar_scan_spectral_chain(b.data(),result.data()+3*start,scanDye.data(),scanResponse.data(),s,i);
        }
      }
      auto e=test::pointwise_oracle_error(full.data(),ref.data(),full.size());
      bool same=!memcmp(full.data(),chunk.data(),4*full.size());
      printf("run=%d max=%.10g rms=%.10g same=%d\n",run,e.max_abs,e.rms,same);
      if(!(same && e.max_abs<=2e-5 && e.rms<=5e-6))return 1;
    }
}
