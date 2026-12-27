// SPDX-License-Identifier: GPL-3.0-or-later
// Port of Argentroom Android CreativeWhiteBalance.kt. This is the relative
// intentional Bradford D50/ROMM grade, NOT sensor white balance or a film
// illuminant replacement. Only operate on actual linear ProPhoto FP32.
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
namespace ar_wb {
using Mat=std::array<double,9>;
using Vec=std::array<double,3>;
using Matrix=std::array<float,9>;
constexpr float neutral_epsilon=1e-3f;
constexpr size_t max_borrowed_pixels=2'000'000;
inline bool valid(float temp,float tint)noexcept{return std::isfinite(temp)&&std::abs(temp)<=100.f&&std::isfinite(tint)&&std::abs(tint)<=100.f;}
inline bool neutral(float temp,float tint)noexcept{return std::abs(temp)<neutral_epsilon&&std::abs(tint)<neutral_epsilon;}
inline Vec white(double cct)noexcept{
    double x,y;
    if(cct>=4000.){
        const double t1=1.e3/cct,t2=1.e6/(cct*cct),t3=1.e9/(cct*cct*cct);
        x=cct<=7000.?.244063+.09911*t1+2.9678*t2-4.6070*t3:
                        .237040+.24748*t1+1.9018*t2-2.0064*t3;
        y=-3.000*x*x+2.870*x-.275;
    }else{
        const double t2=cct*cct,t3=t2*cct;
        x=cct<=4000.?-.2661239e9/t3-.2343589e6/t2+.8776956e3/cct+.179910:
                        -3.0258469e9/t3+2.1070379e6/t2+.2226347e3/cct+.240390;
        const double x2=x*x,x3=x2*x;
        if(cct<=2222.)y=-1.1063814*x3-1.34811020*x2+2.18555832*x-.20219683;
        else if(cct<=4000.)y=-.9549476*x3-1.37418593*x2+2.09137015*x-.16748867;
        else y=3.0817580*x3-5.87338670*x2+3.75112997*x-.37001483;
    }
    return {x/y,1.,(1.-x-y)/y};
}
constexpr Mat rgb_xyz={.7976749,.1351917,.0313534,.2880402,.7118741,.0000857,0.,0.,.8252100};
constexpr Mat xyz_rgb={1.3459433,-.2556075,-.0511118,-.5445989,1.5081673,.0205351,0.,0.,1.2118128};
constexpr Mat bradford={.8951,.2664,-.1614,-.7502,1.7135,.0367,.0389,-.0685,1.0296};
constexpr Mat bradford_inv={.9869929,-.1470543,.1599627,.4323053,.5183603,.0492912,-.0085287,.0400428,.9684867};
inline Mat mul(const Mat& a,const Mat& b)noexcept{
    Mat o{};
    for(int r=0;r<3;++r)for(int c=0;c<3;++c){
        double s=0;
        for(int k=0;k<3;++k)s+=a[r*3+k]*b[k*3+c];
        o[r*3+c]=s;
    }
    return o;
}
inline Vec mul(const Mat& m,const Vec& v)noexcept{
    return {m[0]*v[0]+m[1]*v[1]+m[2]*v[2],m[3]*v[0]+m[4]*v[1]+m[5]*v[2],m[6]*v[0]+m[7]*v[1]+m[8]*v[2]};
}
inline Matrix matrix(float temp,float tint)noexcept{
    if(neutral(temp,tint))return {1.f,0.f,0.f,0.f,1.f,0.f,0.f,0.f,1.f};
    constexpr double d50=5003.,base_mired=1.e6/d50;
    const double target=1.e6/(base_mired+(double(temp)/100.)*110.);
    const auto a=mul(bradford,white(d50)),b=mul(bradford,white(target));
    const Mat diag={b[0]/a[0],0.,0.,0.,b[1]/a[1],0.,0.,0.,b[2]/a[2]};
    Mat m=mul(xyz_rgb,mul(mul(bradford_inv,mul(diag,bradford)),rgb_xyz));
    const double green=1.-(double(tint)/100.)*.18;
    for(int i=3;i<6;++i)m[i]*=green;
    Matrix out{};
    for(int i=0;i<9;++i)out[i]=static_cast<float>(m[i]);
    return out;
}
// Identical FP32 evaluation order to Android: no clipping, no FMA.
inline void pixel(float* v,const Matrix& m)noexcept{
    const float r=v[0],g=v[1],b=v[2];
    v[0]=m[0]*r+m[1]*g+m[2]*b;
    v[1]=m[3]*r+m[4]*g+m[5]*b;
    v[2]=m[6]*r+m[7]*g+m[8]*b;
}
// Caller owns the complete scratch buffer; cancellation invalidates it.
inline bool apply(float* rgb,size_t pixels,float temp,float tint,int(*cancel)(void*)=nullptr,void* user=nullptr)noexcept{
    if(!valid(temp,tint)||!rgb||!pixels)return false;
    if(neutral(temp,tint))return !(cancel&&cancel(user));
    const auto m=matrix(temp,tint);
    for(size_t i=0;i<pixels;++i){
        if((i&1023)==0&&cancel&&cancel(user))return false;
        pixel(rgb+3*i,m);
    }
    return !(cancel&&cancel(user));
}
}
