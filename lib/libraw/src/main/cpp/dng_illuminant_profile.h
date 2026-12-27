/* Experimental single-profile DNG camera calibration. GPL-3.0-or-later.
 * Based on Adobe DNG Specification 1.7.1, Camera Model / Color Processing.
 * This product includes DNG technology under license by Adobe.
 * Original bounded implementation; not a DCP renderer or a scene-illuminant detector.
 * Only explicit as-shot calibration requests may use this path. */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

namespace argentroom::dngcolor {
using V = std::array<double,3>;
using M = std::array<double,9>;
constexpr M identity{1,0,0,0,1,0,0,0,1};
constexpr V white50{0.96422,1.0,0.82521};
constexpr M bradford{.8951,.2664,-.1614,-.7502,1.7135,.0367,.0389,-.0685,1.0296};
constexpr M prophotoToXyz{.7976749,.1351917,.0313534,.2880402,.7118741,.0000857,0,0,.82521};
// Pinned LibRaw 0.22.2 output_color=ACES uses these D65-adapted coefficients.
constexpr M librawAces{.43968015,.38295299,.17736686,.08978964,.81343316,.09677734,.01754827,.11156156,.87089017};
// Same locked coefficients as raw_decoder.cpp; the final output remains linear ProPhoto.
constexpr M acesToProphoto{1.2393803417847302,-.16396782280140051,-.075233383798369968,.0036113618663812341,1.0896136492217019,-.093265792081978632,-.00205967931567552,-.0022515883414713734,1.0045855773288515};
inline double norm(const M& m){double n=0;for(int i=0;i<3;++i)n=std::max(n,std::abs(m[3*i])+std::abs(m[3*i+1])+std::abs(m[3*i+2]));return n;}
inline bool bounded(const M& m,double limit=16){for(double x:m)if(!std::isfinite(x)||std::abs(x)>limit)return false;return true;}
inline bool positive(const V& v,double min=0){for(double x:v)if(!std::isfinite(x)||x<=min)return false;return true;}
inline M mul(const M&a,const M&b){M c{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)c[3*i+j]+=a[3*i+k]*b[3*k+j];return c;}
inline V mul(const M&a,const V&b){V c{};for(int i=0;i<3;++i)for(int k=0;k<3;++k)c[i]+=a[3*i+k]*b[k];return c;}
inline M diag(V v){return {v[0],0,0,0,v[1],0,0,0,v[2]};}
inline V reciprocal(V a){return {1/a[0],1/a[1],1/a[2]};}
inline M mix(const M&a,const M&b,double g){M c{};for(int i=0;i<9;++i)c[i]=a[i]*g+b[i]*(1-g);return c;}
inline std::optional<M> inverse(const M& a) {
    if(!bounded(a,256)) return {};
    M b{a[4]*a[8]-a[5]*a[7],a[2]*a[7]-a[1]*a[8],a[1]*a[5]-a[2]*a[4],
        a[5]*a[6]-a[3]*a[8],a[0]*a[8]-a[2]*a[6],a[2]*a[3]-a[0]*a[5],
        a[3]*a[7]-a[4]*a[6],a[1]*a[6]-a[0]*a[7],a[0]*a[4]-a[1]*a[3]};
    const double det=a[0]*b[0]+a[1]*b[3]+a[2]*b[6]; if(!std::isfinite(det)||std::abs(det)<1e-10) return {};
    for(auto& x:b)x/=det;
    if(!bounded(b,256)||norm(a)*norm(b)>100) return {};
    return b;
}
struct XY{double x,y;};
inline std::optional<XY> chromaticity(const V& a){const double s=a[0]+a[1]+a[2];if(!positive(a)||s<1e-12)return{};return XY{a[0]/s,a[1]/s};}
inline V xyz(XY w){return {w.x/w.y,1.,(1-w.x-w.y)/w.y};}
inline XY uv(XY w){const double d=1.5-w.x+6*w.y;return {2*w.x/d,3*w.y/d};}
// Kang et al. (2002): analytical Planckian-locus approximation, 1667..25000 K.
// CCT is obtained by a separate bounded minimization in CIE 1960 uv. Inexact
// near the locus endpoints; we do not extrapolate the calibrated camera range.
inline XY planck(double t){
    const double x=t<=4000? -.2661239e9/(t*t*t)-.2343580e6/(t*t)+.8776956e3/t+.179910
                           : -3.0258469e9/(t*t*t)+2.1070379e6/(t*t)+.2226347e3/t+.240390;
    double y;
    if(t<=2222)y=-1.1063814*x*x*x-1.34811020*x*x+2.18555832*x-.20219683;
    else if(t<=4000)y=-.9549476*x*x*x-1.37418593*x*x+2.09137015*x-.16748867;
    else y=3.081758*x*x*x-5.8733867*x*x+3.75112997*x-.37001483;
    return {x,y};
}
struct Temperature {double kelvin;double distance;};
inline Temperature estimate(XY w){const auto target=uv(w);auto cost=[&](double r){const auto q=uv(planck(1/r));const double x=q.x-target.x,y=q.y-target.y;return x*x+y*y;};
    double lo=1./25000,hi=1./1667; for(int i=0;i<48;++i){const double l=lo+(hi-lo)/3,r=hi-(hi-lo)/3;if(cost(l)<cost(r))hi=r;else lo=l;}const double r=(lo+hi)/2;return {1/r,std::sqrt(cost(r))};}
struct Calibration {double kelvin=0;M cm{};M cc=identity;std::optional<M> fm;};
struct Profile {std::array<Calibration,2> lights;V analog{1,1,1};V neutral{};};
struct Solution {M rgbCam;double estimatedKelvin;double uvDistance;double warmWeight;bool usedForward;};
// These calibration tags are defined in the DNG main IFD (IFD0). This reader
// is deliberately independent of image/preview/strip parsing. It never walks
// arbitrary pointers, reads camera-private data, or allocates from tag lengths.
// Unsupported extra profiles / newer triple calibrations / signature mismatch
// must retain the legacy decoder, not invent color information.
inline std::optional<Profile> profileFromDng(const std::uint8_t* data,std::size_t size) {
    if(!data||size<8)return{};const bool be=data[0]=='M'&&data[1]=='M';
    if(!be&&!(data[0]=='I'&&data[1]=='I'))return{};
    auto in=[&](std::size_t at,std::size_t len){return at<=size&&len<=size-at;};
    auto u16=[&](std::size_t at){return be?std::uint16_t((data[at]<<8)|data[at+1]):std::uint16_t(data[at]|(data[at+1]<<8));};
    auto u32=[&](std::size_t at){std::uint32_t v=0;for(int i=0;i<4;++i)v=(v<<8)|data[at+(be?i:3-i)];return v;};
    if(u16(2)!=42)return{};const std::size_t ifd=u32(4);if(!in(ifd,2))return{};
    const auto count=u16(ifd);if(count>2048||!in(ifd+2,std::size_t(count)*12+4))return{};
    struct Tag{std::uint16_t type=0;std::uint32_t n=0;std::size_t at=0;bool present=false;};
    Tag version,cm[2],cc[2],fm[2],ill[2],analog,neutral,whiteXY,csig,psig,extraProfiles;
    for(std::size_t i=0;i<count;++i){const auto at=ifd+2+i*12;const auto id=u16(at);Tag* dst=nullptr;
        switch(id){case 50706:dst=&version;break;case 50721:case 50722:dst=&cm[id-50721];break;
        case 50723:case 50724:dst=&cc[id-50723];break;case 50727:dst=&analog;break;case 50728:dst=&neutral;break;
        case 50729:dst=&whiteXY;break;case 50778:case 50779:dst=&ill[id-50778];break;
        case 50933:dst=&extraProfiles;break; // ExtraCameraProfiles
        case 50931:dst=&csig;break;case 50932:dst=&psig;break;case 50964:case 50965:dst=&fm[id-50964];break;
        default:break;}
        if(!dst)continue;if(dst->present)return{};*dst=Tag{u16(at+2),u32(at+4),at+8,true};
    }
    if(!version.present||version.type!=1||version.n!=4||data[version.at]!=1||data[version.at+1]>5||
       extraProfiles.present||whiteXY.present)return{};
    auto text=[&](const Tag& t,std::array<char,128>& out)->bool {
        if(!t.present)return true;if(t.type!=2||!t.n||t.n>out.size())return false;
        const std::size_t at=t.n<=4?t.at:u32(t.at);if(!in(at,t.n)||data[at+t.n-1]!=0)return false;
        for(std::size_t i=0;i<t.n;++i)out[i]=static_cast<char>(data[at+i]);return true;};
    std::array<char,128> ca{},pa{};if(!text(csig,ca)||!text(psig,pa)||ca!=pa)return{};
    auto rational=[&](const Tag& t,double* out,std::size_t n,bool isSigned){
        if(!t.present||t.type!=(isSigned?10:5)||t.n!=n)return false;
        const std::size_t at=u32(t.at);if(!in(at,n*8))return false;
        auto signed32=[](std::uint32_t v)->double {return v<=0x7fffffffu?double(v):double(v)-4294967296.0;};
        for(std::size_t i=0;i<n;++i){const auto num=u32(at+i*8),den=u32(at+i*8+4);if(!den)return false;
            out[i]=(isSigned?signed32(num):double(num))/(isSigned?signed32(den):double(den));
            if(!std::isfinite(out[i])||std::abs(out[i])>32)return false;}
        return true;
    };
    auto kelvin=[](std::uint16_t code)->double {switch(code){case 17:return 2856;case 23:return 5003;case 20:return 5503;case 21:return 6504;case 22:return 7504;default:return 0;}};
    Profile p;if(!rational(neutral,p.neutral.data(),3,false))return{};
    if(analog.present&&!rational(analog,p.analog.data(),3,false))return{};
    for(int i=0;i<2;++i){auto& d=p.lights[i];if(!ill[i].present||ill[i].type!=3||ill[i].n!=1||!rational(cm[i],d.cm.data(),9,true))return{};
        d.kelvin=kelvin(u16(ill[i].at));if(!d.kelvin)return{};
        if(cc[i].present&&!rational(cc[i],d.cc.data(),9,true))return{};
        if(fm[i].present){M m{};if(!rational(fm[i],m.data(),9,true))return{};d.fm=m;}
    }
    return p;
}

inline std::optional<M> normalizeForward(M a) {
    if(!inverse(a))return{};
    const V s=mul(a,V{1,1,1}); if(!positive(s,0.05)) return{};
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)a[3*i+j]*=white50[i]/s[i];
    return bounded(a)?std::optional<M>{a}:std::nullopt;
}
// DNG single-profile calibration: the AOSP-distributed Adobe reference SDK
// interpolates effective XYZ-to-individual-camera calibration, and separately
// calibration/forward matrices. Camera neutral is in the *individual* camera
// space. ForwardMatrix maps balanced *reference* camera RGB to PCS D50.
// Independent reconstruction of the exact *existing* LibRaw daylight matrix.
// A vendor override or other DNG profile route should not be replaced.
inline std::optional<M> legacyDaylight(const Profile& p){
    constexpr M sRgbToXyz{.4124564,.3575761,.1804375,.2126729,.7151522,.0721750,.0193339,.1191920,.9503041};
    const Calibration* c=&p.lights[0];if(p.lights[1].kelvin>c->kelvin)c=&p.lights[1];
    if(c->kelvin<5000)return{};
    M m=mul(mul(mul(diag(p.analog),c->cc),c->cm),sRgbToXyz);
    const auto rows=mul(m,V{1,1,1});if(!positive(rows,.001))return{};
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)m[3*i+j]/=rows[i];return inverse(m);
}
inline std::optional<Solution> solve(Profile p,bool indoorOnly=true){
    if(!positive(p.neutral,0.01)||!positive(p.analog,0.01))return{};
    const double maxN=*std::max_element(p.neutral.begin(),p.neutral.end());
    for(auto& n:p.neutral)n/=maxN;
    if(*std::min_element(p.neutral.begin(),p.neutral.end())<0.0625 || *std::max_element(p.analog.begin(),p.analog.end())>8)return{};
    if(p.lights[0].kelvin>p.lights[1].kelvin)std::swap(p.lights[0],p.lights[1]);
    const auto& a=p.lights[0];const auto& b=p.lights[1];
    if(a.kelvin!=2856 || b.kelvin<5000 || b.kelvin>7504 || !inverse(a.cm)||!inverse(b.cm)||!inverse(a.cc)||!inverse(b.cc))return{};
    const M analog=diag(p.analog), e1=mul(mul(analog,a.cc),a.cm),e2=mul(mul(analog,b.cc),b.cm);
    auto weight=[&](XY point){const auto t=estimate(point);return std::clamp((1/t.kelvin-1/b.kelvin)/(1/a.kelvin-1/b.kelvin),0.,1.);};
    XY w{.34567,.35850};bool converged=false;
    for(int step=0;step<40;++step){auto inv=inverse(mix(e1,e2,weight(w)));if(!inv)return{};const auto next=chromaticity(mul(*inv,p.neutral));if(!next)return{};
        const auto delta=std::abs(next->x-w.x)+std::abs(next->y-w.y);w=*next;if(delta<1e-8){converged=true;break;}}
    if(!converged)return{};
    const auto t=estimate(w);const double g=weight(w);
    // Never infer that a low estimated CCT proves indoor light. Off-locus
    // LED/mixed-light spectra and extrapolation remain explicitly unsupported.
    // In opt-in indoor mode also preserve the proved legacy daylight route.
    if(t.distance>.012 || t.kelvin<a.kelvin*.98 || t.kelvin>b.kelvin*1.02 || (indoorOnly&&t.kelvin>4500))return{};
    const M e=mix(e1,e2,g);M toPCS{};bool forward=false;
    if(a.fm||b.fm){
        auto fa=a.fm?normalizeForward(*a.fm):std::optional<M>{};auto fb=b.fm?normalizeForward(*b.fm):std::optional<M>{};
        if((a.fm&&!fa)||(b.fm&&!fb))return{};
        const M f=fa&&fb?mix(*fa,*fb,g):fa?*fa:*fb;
        const auto r=inverse(mul(analog,mix(a.cc,b.cc,g)));if(!r)return{};const V n=mul(*r,p.neutral);if(!positive(n,.001))return{};
        toPCS=mul(mul(f,diag(reciprocal(n))),*r);forward=true;
    } else {
        auto inv=inverse(e), invB=inverse(bradford);if(!inv||!invB)return{};
        const V src=mul(bradford,xyz(w)),dst=mul(bradford,white50);if(!positive(src,.001)||!positive(dst,.001))return{};
        V ratio{};for(int i=0;i<3;++i){ratio[i]=dst[i]/src[i];if(ratio[i]<.1||ratio[i]>10)return{};}
        toPCS=mul(mul(mul(*invB,diag(ratio)),bradford),*inv);
        const double scale=mul(toPCS,p.neutral)[1];if(!std::isfinite(scale)||scale<=.001)return{};for(auto& v:toPCS)v/=scale;
    }
    // LibRaw has already applied AsShotNeutral gains. Convert the *balanced*
    // sensor triplet into PCS without a second white-balance transform, and
    // compensate for the app's unchanged ACES -> ProPhoto output conversion.
    const auto xyzToPro=inverse(prophotoToXyz), appOutputInverse=inverse(mul(acesToProphoto,librawAces));if(!xyzToPro||!appOutputInverse)return{};
    const M rgb=mul(mul(mul(*appOutputInverse,*xyzToPro),toPCS),diag(p.neutral));
    if(!bounded(rgb,4)||!inverse(rgb))return{};
    const V neutral=mul(rgb,V{1,1,1});for(double v:neutral)if(std::abs(v-1)>.003)return{};
    return Solution{rgb,t.kelvin,t.distance,g,forward};
}
} // namespace argentroom::dngcolor
