/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ARGENTROOM_TONE_CURVE_H
#define ARGENTROOM_TONE_CURVE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define AR_TONE_POINTS 16
#define AR_TONE_CHANNELS 4
/* Raw Android-compatible point model: 0 master, 1 red, 2 green, 3 blue.
 * Inactive preserves all dormant settings; zero count is strict identity. */
typedef struct {
    int32_t active;
    float contrast;
    int32_t count[AR_TONE_CHANNELS];
    float x[AR_TONE_CHANNELS][AR_TONE_POINTS];
    float y[AR_TONE_CHANNELS][AR_TONE_POINTS];
} ARToneCurve;
int32_t ar_tone_curve_validate(const ARToneCurve* curve);
int32_t ar_tone_curve_equal(const ARToneCurve* a,const ARToneCurve* b);
int32_t ar_tone_curve_count(const ARToneCurve* curve,int32_t channel);
int32_t ar_tone_curve_point(const ARToneCurve* curve,int32_t channel,int32_t point,float* x,float* y);
int32_t ar_tone_curve_set_channel(ARToneCurve* curve,int32_t channel,const float* x,const float* y,int32_t count);
/* Raw-channel sample for editor display. composed_master=1 on master
 * samples the exact current active contrast-under-master control points;
 * inactive composed output is identity. Count 2..512. No rendered pixels. */
int32_t ar_tone_curve_sample(const ARToneCurve* curve,int32_t channel,int32_t composed_master,float* out,int32_t count);
#ifdef __cplusplus
}
#endif
#endif
