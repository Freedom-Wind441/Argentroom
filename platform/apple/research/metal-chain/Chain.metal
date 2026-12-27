// SPDX-FileCopyrightText: 2026 Argentroom Android contributors
// SPDX-License-Identifier: GPL-3.0-only
// Derived from gpu/{filming,printing,scan_spectral_chain}.comp @ a82a94c
#ifdef __METAL_VERSION__
#include <metal_stdlib>
#pragma METAL fp math_mode(safe)
#pragma METAL fp contract(off)
using namespace metal;
#define BUF(n) [[buffer(n)]]
#define IDX [[thread_position_in_grid]]
#else
#include <algorithm>
#include <cmath>
using namespace std;
using uint=unsigned;
#define BUF(n)
#define IDX
#define device
#define constant const
#define thread
#define kernel
#endif
struct Push0 {
    uint  npix;
    uint  groups_x;
    uint  total_groups;
    int   L;
    int   n;
    float exp_mult;
    float shift;
    float m[9];
};

float finite_or0(float v, float fallback) {
    return (isnan(v) || isinf(v)) ? fallback : v;
}

float mitchell(float t) {
    const float B = 1.0f / 3.0f;
    const float C = 1.0f / 3.0f;
    float x = abs(t);
    if (x < 1.0f)
        return (1.0f / 6.0f) * ((12.0f - 9.0f * B - 6.0f * C) * x * x * x +
                              (-18.0f + 12.0f * B + 6.0f * C) * x * x + (6.0f - 2.0f * B));
    if (x < 2.0f)
        return (1.0f / 6.0f) * ((-B - 6.0f * C) * x * x * x + (6.0f * B + 30.0f * C) * x * x +
                              (-12.0f * B - 48.0f * C) * x + (8.0f * B + 24.0f * C));
    return 0.0f;
}

int safe_index(int idx, int L) {
    if (idx < 0) return -idx;
    if (idx >= L) return 2 * (L - 1) - idx;
    return idx;
}

float cubic_bf(float coord, int L, thread int& base) {
    if (coord <= 0.0f) coord = 0.0f;
    else if (coord >= float(L - 1)) coord = float(L - 1);
    if (coord >= float(L - 1)) { base = L - 2; return 1.0f; }
    int b = int(floor(coord));
    base = clamp(b, 0, L - 2);
    return coord - float(base);
}

float arlog0(float v) { return log2(v) * 0.30102999566398119521f; }

float interp_dev(device const float* dev_axis, device const float* dev_curve, int n, float x, int c) {

    float x0 = dev_axis[c], xN = dev_axis[(n - 1) * 3 + c];
    if (x <= x0) return dev_curve[c];
    if (x >= xN) return dev_curve[(n - 1) * 3 + c];
    int low = 0;
    int high = n - 1;
    while (high - low > 1) {
        int middle = low + (high - low) / 2;
        if (x < dev_axis[middle * 3 + c]) high = middle;
        else low = middle;
    }
    float xl = dev_axis[low * 3 + c], xh = dev_axis[high * 3 + c];
    float dx = xh - xl;
    float t = (dx != 0.0f) ? (x - xl) / dx : 0.0f;
    float y0 = dev_curve[low * 3 + c], y1 = dev_curve[high * 3 + c];
    return y0 + t * (y1 - y0);
}

float interp_dir(device const float* dir_axis, device const float* dir_curve, int n, float x, int c) {

    float x0 = dir_axis[c], xN = dir_axis[(n - 1) * 3 + c];
    if (x <= x0) return dir_curve[c];
    if (x >= xN) return dir_curve[(n - 1) * 3 + c];
    int low = 0;
    int high = n - 1;
    while (high - low > 1) {
        int middle = low + (high - low) / 2;
        if (x < dir_axis[middle * 3 + c]) high = middle;
        else low = middle;
    }
    float xl = dir_axis[low * 3 + c], xh = dir_axis[high * 3 + c];
    float dx = xh - xl;
    float t = (dx != 0.0f) ? (x - xl) / dx : 0.0f;
    float y0 = dir_curve[low * 3 + c], y1 = dir_curve[high * 3 + c];
    return y0 + t * (y1 - y0);
}

kernel void ar_filming(
    device const float* rgb BUF(0),
    device float* dens BUF(1),
    device const float* tc_lut BUF(2),
    device const float* dev_axis BUF(3),
    device const float* dev_curve BUF(4),
    device const float* dir_axis BUF(5),
    device const float* dir_curve BUF(6),
    constant Push0& pc BUF(7),
    uint p IDX) {
    if (p >= pc.npix) return;

    // Explicit containment is part of the production contract. Invalid source
    // components become black before any coordinate/index calculation.
    float r = finite_or0(rgb[p * 3u + 0u], 0.0f);
    float g = finite_or0(rgb[p * 3u + 1u], 0.0f);
    float bch = finite_or0(rgb[p * 3u + 2u], 0.0f);

    float X = 0.7815775876144749f * r + 0.12427353211547089f * g + 0.05084064074531416f * bch;
    float Y = 0.28106991658512925f * r + 0.7111246050020191f * g + 0.0078043503519031375f * bch;
    float Z = 0.0008785229438793953f * r + 0.0012166783269637077f * g + 0.9190442562432091f * bch;
    float bsum = X + Y + Z;
    float denom = max(bsum, 1e-10f);
    float cx = clamp(X / denom, 0.0f, 1.0f);
    float cy = clamp(Y / denom, 0.0f, 1.0f);
    float qy = clamp(cy / max(1.0f - cx, 1e-10f), 0.0f, 1.0f);
    float qx = clamp((1.0f - cx) * (1.0f - cx), 0.0f, 1.0f);
    float bmul = finite_or0(bsum, 0.0f);

    int L = pc.L;
    float scale = float(L - 1);
    int xb; float xf = cubic_bf(qx * scale, L, xb);
    int yb; float yf = cubic_bf(qy * scale, L, yb);
    float wx[4] = {mitchell(xf + 1.0f), mitchell(xf), mitchell(xf - 1.0f), mitchell(xf - 2.0f)};
    float wy[4] = {mitchell(yf + 1.0f), mitchell(yf), mitchell(yf - 1.0f), mitchell(yf - 2.0f)};
    float acc0 = 0.0f, acc1 = 0.0f, acc2 = 0.0f, wsum = 0.0f;
    for (int i = 0; i < 4; ++i) {
        int xi = safe_index(xb - 1 + i, L);
        for (int j = 0; j < 4; ++j) {
            int yj = safe_index(yb - 1 + j, L);
            float w = wx[i] * wy[j];
            wsum += w;
            int cell = (xi * L + yj) * 3;
            acc0 += w * tc_lut[cell + 0];
            acc1 += w * tc_lut[cell + 1];
            acc2 += w * tc_lut[cell + 2];
        }
    }
    if (wsum != 0.0f) { acc0 /= wsum; acc1 /= wsum; acc2 /= wsum; }

    float lr0 = arlog0(max(acc0 * bmul * pc.exp_mult, 0.0f) + 1e-10f);
    float lr1 = arlog0(max(acc1 * bmul * pc.exp_mult, 0.0f) + 1e-10f);
    float lr2 = arlog0(max(acc2 * bmul * pc.exp_mult, 0.0f) + 1e-10f);
    float d0 = interp_dev(dev_axis, dev_curve, pc.n, lr0, 0);
    float d1 = interp_dev(dev_axis, dev_curve, pc.n, lr1, 1);
    float d2 = interp_dev(dev_axis, dev_curve, pc.n, lr2, 2);
    float s0 = d0 + pc.shift * d0 * d0;
    float s1 = d1 + pc.shift * d1 * d1;
    float s2 = d2 + pc.shift * d2 * d2;
    float o0 = interp_dir(dir_axis, dir_curve, pc.n, lr0 - (s0 * pc.m[0] + s1 * pc.m[3] + s2 * pc.m[6]), 0);
    float o1 = interp_dir(dir_axis, dir_curve, pc.n, lr1 - (s0 * pc.m[1] + s1 * pc.m[4] + s2 * pc.m[7]), 1);
    float o2 = interp_dir(dir_axis, dir_curve, pc.n, lr2 - (s0 * pc.m[2] + s1 * pc.m[5] + s2 * pc.m[8]), 2);
    dens[p * 3u + 0u] = finite_or0(o0, 1e4f);
    dens[p * 3u + 1u] = finite_or0(o1, 1e4f);
    dens[p * 3u + 2u] = finite_or0(o2, 1e4f);
}

struct Push1 {
    uint  npix;
    uint  groups_x;
    uint  total_groups;
    int   n;
    float midgray;
    float mult;
    float pf0, pf1, pf2;
};

float finite_or1(float v, float fallback) {
    return (isnan(v) || isinf(v)) ? fallback : v;
}

float arlog1(float v) { return log2(v) * 0.30102999566398119521f; }

float interp_paper(device const float* paper_axis, device const float* paper_curve, int n, float x, int c) {

    float x0 = paper_axis[c], xN = paper_axis[(n - 1) * 3 + c];
    if (x <= x0) return paper_curve[c];
    if (x >= xN) return paper_curve[(n - 1) * 3 + c];
    int low = 0;
    int high = n - 1;
    while (high - low > 1) {
        int middle = low + (high - low) / 2;
        if (x < paper_axis[middle * 3 + c]) high = middle;
        else low = middle;
    }
    float xl = paper_axis[low * 3 + c], xh = paper_axis[high * 3 + c];
    float dx = xh - xl;
    float t = (dx != 0.0f) ? (x - xl) / dx : 0.0f;
    float y0 = paper_curve[low * 3 + c], y1 = paper_curve[high * 3 + c];
    return y0 + t * (y1 - y0);
}

kernel void ar_printing(
    device const float* cmy BUF(0),
    device float* dens BUF(1),
    device const float* dye BUF(2),
    device const float* isens BUF(3),
    device const float* paper_axis BUF(4),
    device const float* paper_curve BUF(5),
    constant Push1& pc BUF(6),
    uint p IDX) {
    if (p >= pc.npix) return;

    // A bad upstream density must never leave the resident chain as NaN. 1e4f
    // makes spectral transmittance underflow to zero, matching scan containment.
    float c0 = finite_or1(cmy[p * 3u + 0u], 1e4f);
    float c1 = finite_or1(cmy[p * 3u + 1u], 1e4f);
    float c2 = finite_or1(cmy[p * 3u + 2u], 1e4f);
    float R0 = 0.0f, R1 = 0.0f, R2 = 0.0f;
    for (int l = 0; l < 81; ++l) {
        float D = c0 * dye[l * 3 + 0] + c1 * dye[l * 3 + 1] + c2 * dye[l * 3 + 2];
        float T = pow(10.0f, -D);
        R0 += T * isens[l * 3 + 0];
        R1 += T * isens[l * 3 + 1];
        R2 += T * isens[l * 3 + 2];
    }
    R0 = R0 * pc.midgray + pc.pf0;
    R1 = R1 * pc.midgray + pc.pf1;
    R2 = R2 * pc.midgray + pc.pf2;

    float lr0 = arlog1(max(R0, 0.0f) + 1e-10f);
    float lr1 = arlog1(max(R1, 0.0f) + 1e-10f);
    float lr2 = arlog1(max(R2, 0.0f) + 1e-10f);
    float r0 = pow(10.0f, lr0) * pc.mult;
    float r1 = pow(10.0f, lr1) * pc.mult;
    float r2 = pow(10.0f, lr2) * pc.mult;
    lr0 = arlog1(max(r0, 0.0f) + 1e-10f);
    lr1 = arlog1(max(r1, 0.0f) + 1e-10f);
    lr2 = arlog1(max(r2, 0.0f) + 1e-10f);

    dens[p * 3u + 0u] = finite_or1(interp_paper(paper_axis, paper_curve, pc.n, lr0, 0), 1e4f);
    dens[p * 3u + 1u] = finite_or1(interp_paper(paper_axis, paper_curve, pc.n, lr1, 1), 1e4f);
    dens[p * 3u + 2u] = finite_or1(interp_paper(paper_axis, paper_curve, pc.n, lr2, 2), 1e4f);
}

struct Push2 {
    uint npix;
    uint groups_x;
    uint total_groups;
    float m[12];
};

float cctf(float v) {
    return (v <= 0.0031308f) ? (12.92f * v) : (1.055f * pow(v, 1.0f / 2.4f) - 0.055f);
}

float finite_or2(float v, float fallback) {
    return (isnan(v) || isinf(v)) ? fallback : v;
}

kernel void ar_scan_spectral_chain(
    device const float* cmy BUF(0),
    device float* rgb BUF(1),
    device const float* dye BUF(2),
    device const float* icmf BUF(3),
    constant Push2& pc BUF(4),
    uint p IDX) {
    if (p >= pc.npix) return;
    float c = finite_or2(cmy[p * 3u + 0u], 1e4f);
    float mch = finite_or2(cmy[p * 3u + 1u], 1e4f);
    float y = finite_or2(cmy[p * 3u + 2u], 1e4f);
    float X = 0.0f, Y = 0.0f, Z = 0.0f;
    for (int b = 0; b < 81; ++b) {
        float D = c * dye[b * 3 + 0] + mch * dye[b * 3 + 1] + y * dye[b * 3 + 2];
        float T = finite_or2(pow(10.0f, -finite_or2(D, 1e4f)), 0.0f);
        X += T * icmf[b * 3 + 0];
        Y += T * icmf[b * 3 + 1];
        Z += T * icmf[b * 3 + 2];
    }
    float r = pc.m[0] * X + pc.m[1] * Y + pc.m[2] * Z;
    float g = pc.m[4] * X + pc.m[5] * Y + pc.m[6] * Z;
    float bch = pc.m[8] * X + pc.m[9] * Y + pc.m[10] * Z;
    rgb[p * 3u + 0u] = clamp(finite_or2(cctf(r), 0.0f), 0.0f, 1.0f);
    rgb[p * 3u + 1u] = clamp(finite_or2(cctf(g), 0.0f), 0.0f, 1.0f);
    rgb[p * 3u + 2u] = clamp(finite_or2(cctf(bch), 0.0f), 0.0f, 1.0f);
}

