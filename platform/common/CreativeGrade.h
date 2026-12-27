// SPDX-License-Identifier: GPL-3.0-or-later
// Native sRGB display grade; equivalent formulas to Android OutputCctf,
// ColorGrade, GamutCompress and Oklab. This is a creative *post-development*
// operation, not a film sensitivity, exposure correction or spectral LUT.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "DisplayPacking.h"
namespace ar_grade {
inline bool valid(float sat,float vib,float gamut) noexcept {
    return std::isfinite(sat)&&std::abs(sat)<=100.f&&std::isfinite(vib)&&std::abs(vib)<=100.f
        &&std::isfinite(gamut)&&gamut>=0.f&&gamut<=100.f;
}
inline float fpow(float x,float e) noexcept{return static_cast<float>(std::pow(double(x),double(e)));}
inline float decode(float x) noexcept{return x<=.04045f?x/12.92f:fpow((x+.055f)/1.055f,2.4f);}
inline float encode(float x) noexcept{
    const float l=std::max(x,0.f);
    return std::clamp(l<=.0031308f?12.92f*l:1.055f*fpow(l,1.f/2.4f)-.055f,0.f,1.f);
}
struct Controls {
    float sat,vib,gamut;
    std::array<double,3> scale{};
    static constexpr std::array<float,3> thr{.815f,.803f,.880f};
    static constexpr std::array<float,3> lim{1.147f,1.264f,1.312f};
    static constexpr double power=double(1.2f);
    Controls(float s,float v,float g) noexcept:sat(s/100.f),vib(v/100.f),gamut(g/100.f){
        if(gamut>0.f)for(size_t i=0;i<3;++i){
            const double t=thr[i],l=lim[i];
            scale[i]=(l-t)/std::pow(std::pow((1.-t)/(l-t),-power)-1.,1./power);
        }
    }
    bool active()const noexcept{return sat!=0.f||vib!=0.f||gamut>0.f;}
    float compress(float distance,size_t i)const noexcept {
        if(distance<thr[i])return distance;
        const double d=distance,t=thr[i];
        return static_cast<float>(t+(d-t)/std::pow(1.+std::pow((d-t)/scale[i],power),1./power));
    }
    void apply(float (&rgb)[3])const noexcept {
        if(!active())return;
        // A failed upstream sample must not pollute its neighbours or
        // create a newly bright channel. The old display byte rule treats
        // nonfinite components as zero; retain that per-channel handling.
        if(!std::isfinite(rgb[0])||!std::isfinite(rgb[1])||!std::isfinite(rgb[2]))return;
        for(auto& x:rgb)x=decode(x);
        if(gamut>0.f){
            const float ach=std::max(rgb[0],std::max(rgb[1],rgb[2]));
            if(ach>0.f)for(size_t i=0;i<3;++i){
                const float dist=(ach-rgb[i])/ach;
                const float compressed=ach*(1.f-compress(dist,i));
                rgb[i]+=gamut*(compressed-rgb[i]);
            }
        }
        if(sat!=0.f||vib!=0.f){
            const float r=rgb[0],g=rgb[1],b=rgb[2];
            const float l=.4122214708f*r+.5363325363f*g+.0514459929f*b;
            const float m=.2119034982f*r+.6806995451f*g+.1073969566f*b;
            const float s=.0883024619f*r+.2817188376f*g+.6299787005f*b;
            const float ll=static_cast<float>(std::cbrt(double(l))),mm=static_cast<float>(std::cbrt(double(m))),ss=static_cast<float>(std::cbrt(double(s)));
            const float L=.2104542553f*ll+.7936177850f*mm-.0040720468f*ss;
            float A=1.9779984951f*ll-2.4285922050f*mm+.4505937099f*ss;
            float B=.0259040371f*ll+.7827717662f*mm-.8086757660f*ss;
            const float c=static_cast<float>(std::hypot(double(A),double(B)));
            const float weight=(1.f+sat)*(1.f+vib*static_cast<float>(std::exp(double(-c/.12f))));
            A*=weight;B*=weight;
            const float l2=L+.3963377774f*A+.2158037573f*B;
            const float m2=L-.1055613458f*A-.0638541728f*B;
            const float s2=L-.0894841775f*A-1.2914855480f*B;
            const float lc=l2*l2*l2,mc=m2*m2*m2,sc=s2*s2*s2;
            rgb[0]=4.0767416621f*lc-3.3077115913f*mc+.2309699292f*sc;
            rgb[1]=-1.2684380046f*lc+2.6097574011f*mc-.3413193965f*sc;
            rgb[2]=-.0041960863f*lc-.7034186147f*mc+1.7076147010f*sc;
        }
        for(auto& x:rgb)x=encode(x);
    }
};
// The same owning-buffer proof as DisplayPacking: output writes a 4-byte
// prefix only after reading all three 12-byte input components. No extra
// whole frame and no work at all on the legacy neutral route.
inline bool compact(float* owned,size_t pixels,const Controls& grade,int(*cancel)(void*)=nullptr,void* user=nullptr) noexcept {
    if(!grade.active())return ar_display::compact(owned,pixels,cancel,user);
    if(!owned||!pixels||pixels>std::numeric_limits<size_t>::max()/(3*sizeof(float)))return false;
    auto* out=reinterpret_cast<unsigned char*>(owned);
    for(size_t i=0;i<pixels;++i){
        if((i&0xfffu)==0&&cancel&&cancel(user))return false;
        float rgb[3]={owned[3*i],owned[3*i+1],owned[3*i+2]};grade.apply(rgb);
        out[4*i]=ar_display::byte(rgb[0]);out[4*i+1]=ar_display::byte(rgb[1]);out[4*i+2]=ar_display::byte(rgb[2]);out[4*i+3]=255;
    }
    return !(cancel&&cancel(user));
}
}
