/* Argentroom native contrast and raw point-curve composition.
 * Exact port of Android ContrastCurve.kt and ToneCurveMath.sample().
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "include/ARToneCurve.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ar_curve {
constexpr int max_points=16;
constexpr int lut_n=256;
struct Point{float x,y;};
struct Channel{int count=0;std::array<Point,max_points> points{};};
constexpr float pivot=.46f;
constexpr std::array<float,7> grid{0.f,.15f,.30f,pivot,.64f,.82f,1.f};

inline bool valid(const Channel& c) noexcept{
    if(c.count<0||c.count>max_points)return false;
    for(int i=0;i<c.count;++i){
        const auto p=c.points[i];
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||p.x<0.f||p.x>1.f||p.y<0.f||p.y>1.f||
           (i>0&&p.x-c.points[i-1].x<.00001f))return false;
    }
    return true;
}
inline bool valid_contrast(float contrast) noexcept{
    return std::isfinite(contrast)&&contrast>=-100.f&&contrast<=100.f;
}
inline Channel from_state(const ARToneCurve& c,int channel){
    Channel out;out.count=c.count[channel];
    for(int i=0;i<out.count&&i<max_points;++i)out.points[i]={c.x[channel][i],c.y[channel][i]};
    return out;
}
inline bool valid_state(const ARToneCurve& c){
    if((c.active!=0&&c.active!=1)||!valid_contrast(c.contrast))return false;
    for(int ch=0;ch<AR_TONE_CHANNELS;++ch)if(!valid(from_state(c,ch)))return false;
    return true;
}
inline bool identity(const Channel& c) noexcept{
    if(c.count<2)return true;
    for(int i=0;i<c.count;++i)if(c.points[i].x!=c.points[i].y)return false;
    return true;
}
inline float gamma(float contrast){
    return static_cast<float>(std::pow(2.,static_cast<double>(contrast/100.f)));
}
inline float contrast_at(float x,float contrast){
    const float xc=std::clamp(x,0.f,1.f);
    const double g=gamma(contrast);
    const double y=xc<pivot?
        double(pivot)*std::pow(double(xc/pivot),g):
        1.-double(1.f-pivot)*std::pow(double((1.f-xc)/(1.f-pivot)),g);
    return std::clamp(static_cast<float>(y),0.f,1.f);
}
// Exact Kotlin sampler at a caller's N, used by contrast's 256-sample
// composition. No interpolation is applied to an identity channel.
inline void sample(const Channel& c,float* out,int n){
    const int denom=std::max(1,n-1);
    if(identity(c)){
        for(int k=0;k<n;++k)out[k]=float(k)/float(denom);
        return;
    }
    const int segs=c.count-1;
    std::array<float,max_points> xs{},ys{},d{},m{};
    for(int i=0;i<c.count;++i){xs[i]=c.points[i].x;ys[i]=c.points[i].y;}
    for(int i=0;i<segs;++i){
        const float dx=xs[i+1]-xs[i];
        d[i]=dx>0.f?(ys[i+1]-ys[i])/dx:0.f;
    }
    m[0]=d[0];m[c.count-1]=d[segs-1];
    for(int i=1;i<c.count-1;++i)m[i]=.5f*(d[i-1]+d[i]);
    for(int i=0;i<segs;++i){
        if(d[i]==0.f){m[i]=0.f;m[i+1]=0.f;}
        else{
            const float a=m[i]/d[i],b=m[i+1]/d[i],s=a*a+b*b;
            if(s>9.f){const float t=3.f/std::sqrt(s);m[i]=t*a*d[i];m[i+1]=t*b*d[i];}
        }
    }
    int seg=0;
    for(int k=0;k<n;++k){
        const float x=float(k)/float(denom);
        if(x<=xs[0])out[k]=std::clamp(ys[0],0.f,1.f);
        else if(x>=xs[c.count-1])out[k]=std::clamp(ys[c.count-1],0.f,1.f);
        else{
            while(seg<segs-1&&x>xs[seg+1])++seg;
            const float h=xs[seg+1]-xs[seg],t=(x-xs[seg])/h,t2=t*t,t3=t2*t;
            const float h00=2.f*t3-3.f*t2+1.f,h10=t3-2.f*t2+t,h01=-2.f*t3+3.f*t2,h11=t3-t2;
            const float y=h00*ys[seg]+h10*h*m[seg]+h01*ys[seg+1]+h11*h*m[seg+1];
            out[k]=std::clamp(y,0.f,1.f);
        }
    }
}
inline float lookup(const std::array<float,lut_n>& lut,float x){
    const float fx=std::clamp(x,0.f,1.f)*float(lut_n-1);
    const int i=int(fx);
    if(i>=lut_n-1)return lut[lut_n-1];
    const float frac=fx-float(i);
    return lut[i]*(1.f-frac)+lut[i+1]*frac;
}
inline Channel compose_master(const Channel& master,float contrast){
    if(contrast==0.f)return master;
    Channel result;
    result.count=static_cast<int>(grid.size());
    const bool plain=identity(master);
    std::array<float,lut_n> lut{};
    if(!plain)sample(master,lut.data(),lut_n);
    for(int i=0;i<result.count;++i){
        const float x=grid[i],y=contrast_at(x,contrast);
        result.points[i]={x,plain?y:lookup(lut,y)};
    }
    return result;
}
} // namespace ar_curve
