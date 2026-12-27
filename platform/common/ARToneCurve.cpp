// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeToneCurveMath.h"
extern "C" {
int32_t ar_tone_curve_validate(const ARToneCurve* curve){return curve&&ar_curve::valid_state(*curve)?0:1;}
int32_t ar_tone_curve_equal(const ARToneCurve* a,const ARToneCurve* b){
    if(!a||!b||!ar_curve::valid_state(*a)||!ar_curve::valid_state(*b)||a->active!=b->active||a->contrast!=b->contrast)return 0;
    for(int c=0;c<AR_TONE_CHANNELS;++c){
        if(a->count[c]!=b->count[c])return 0;
        for(int i=0;i<a->count[c];++i)
            if(a->x[c][i]!=b->x[c][i]||a->y[c][i]!=b->y[c][i])return 0;
    }
    return 1;
}
int32_t ar_tone_curve_count(const ARToneCurve* curve,int32_t channel){
    if(!curve||channel<0||channel>=AR_TONE_CHANNELS||!ar_curve::valid_state(*curve))return -1;
    return curve->count[channel];
}
int32_t ar_tone_curve_point(const ARToneCurve* curve,int32_t channel,int32_t point,float* x,float* y){
    if(!x||!y||point<0||point>=ar_tone_curve_count(curve,channel))return 1;
    *x=curve->x[channel][point];*y=curve->y[channel][point];return 0;
}
int32_t ar_tone_curve_set_channel(ARToneCurve* curve,int32_t channel,const float* x,const float* y,int32_t count){
    if(!curve||channel<0||channel>=AR_TONE_CHANNELS||count<0||count>AR_TONE_POINTS||(count&&(!x||!y)))return 1;
    ar_curve::Channel candidate;candidate.count=count;
    for(int i=0;i<count;++i)candidate.points[i]={x[i],y[i]};
    if(!ar_curve::valid(candidate))return 1;
    curve->count[channel]=count;
    for(int i=0;i<AR_TONE_POINTS;++i){
        curve->x[channel][i]=i<count?candidate.points[i].x:0.f;
        curve->y[channel][i]=i<count?candidate.points[i].y:0.f;
    }
    return 0;
}
int32_t ar_tone_curve_sample(const ARToneCurve* curve,int32_t channel,int32_t composed,float* out,int32_t count){
    if(!curve||!ar_curve::valid_state(*curve)||!out||channel<0||channel>=AR_TONE_CHANNELS||
        count<2||count>512||(composed!=0&&composed!=1)||(composed&&channel!=0))return 1;
    auto c=ar_curve::from_state(*curve,channel);
    if(composed)c=curve->active?ar_curve::compose_master(c,curve->contrast):ar_curve::Channel{};
    ar_curve::sample(c,out,count);return 0;
}
}
