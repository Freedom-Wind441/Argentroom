/* Synthetic color-accuracy controls; no camera photographs or downloaded profiles. */
#include "dng_illuminant_profile.h"
#include "raw_decoder.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace argentroom;
using namespace argentroom::dngcolor;
namespace {
void verify(bool okay,const char* message){if(!okay)throw std::runtime_error(message);}
constexpr int width=320,height=160;
constexpr V patches[10]={{.17,.17,.17},{.31,.31,.31},{.06,.06,.06},{.28,.10,.06},{.08,.32,.11},{.07,.10,.30},{.38,.29,.12},{.24,.13,.29},{.10,.28,.32},{.28,.20,.15}};
Profile synthetic(){Profile p;p.lights[0]={2856,{1.2,-.4,-.1,-.25,1.25,.075,-.06,.12,.7},identity,{}};
 p.lights[1]={6504,{.8,-.2,-.08,-.4,1.25,.2,-.09,.12,.48},identity,{}};return p;}
M cat(V white1,V white2){const auto s=mul(bradford,white1),d=mul(bradford,white2);V r{};for(int i=0;i<3;++i)r[i]=d[i]/s[i];return mul(mul(*inverse(bradford),diag(r)),bradford);}
void append16(std::vector<std::uint8_t>& b, unsigned n){b.push_back(n&255);b.push_back(n>>8);}
void append32(std::vector<std::uint8_t>& b, std::uint32_t n){for(int i=0;i<4;++i)b.push_back(n>>(i*8));}
struct Tag{unsigned type,count;std::vector<std::uint8_t> value;};
std::vector<std::uint8_t> fixture(Profile p,const std::array<V,10>& raw,bool reverse=false,bool newer=false,bool signaturesMatch=true){
 std::map<unsigned,Tag> tags;
 auto nums=[&](unsigned id,unsigned type,std::initializer_list<unsigned> a){Tag t{type,static_cast<unsigned>(a.size()),{}};for(auto v:a){if(type==3)append16(t.value,v);else if(type==4)append32(t.value,v);else t.value.push_back(v);}tags[id]=t;};
 auto txt=[&](unsigned id,const char* name){const auto n=std::strlen(name)+1;tags[id]={2,static_cast<unsigned>(n),std::vector<std::uint8_t>(name,name+n)};};
 auto rat=[&](unsigned id,const auto& a,bool sign){Tag t{sign?10u:5u,static_cast<unsigned>(a.size()),{}};for(double v:a){append32(t.value,static_cast<std::uint32_t>(std::llround(v*1e6)));append32(t.value,1000000);}tags[id]=t;};
 nums(254,4,{0});nums(256,4,{width});nums(257,4,{height});nums(258,3,{16});nums(259,3,{1});nums(262,3,{32803});txt(271,"Argentroom");txt(272,"Synthetic Calibration");nums(273,4,{0});nums(274,3,{1});nums(277,3,{1});nums(278,4,{height});nums(279,4,{width*height*2});nums(284,3,{1});nums(33421,3,{2,2});nums(33422,1,{0,1,1,2});nums(50706,1,{1,newer?6u:4u,0,0});nums(50707,1,{1,1,0,0});txt(50708,"Argentroom hue fixture");nums(50710,1,{0,1,2});nums(50711,3,{1});nums(50713,3,{1,1});rat(50714,std::array<double,1>{64},false);nums(50717,4,{65535});rat(50718,std::array<double,2>{1,1},false);nums(50719,4,{0,0});nums(50720,4,{width,height});rat(50727,p.analog,false);rat(50728,p.neutral,false);rat(50730,std::array<double,1>{0},true);nums(50829,4,{0,0,height,width});
 if(reverse)std::swap(p.lights[0],p.lights[1]);
 for(int i=0;i<2;++i){const auto& l=p.lights[i];nums(50778+i,3,{l.kelvin==2856?17u:21u});rat(50721+i,l.cm,true);rat(50723+i,l.cc,true);if(l.fm)rat(50964+i,*l.fm,true);}
 if(!signaturesMatch){txt(50931,"Camera A");txt(50932,"Profile B");}
 const std::uint32_t dataStart=8+2+12*tags.size()+4;std::vector<std::uint8_t> out{'I','I',42,0,8,0,0,0},payload;append16(out,tags.size());
 for(auto& [id,t]:tags){append16(out,id);append16(out,t.type);append32(out,t.count);if(id==273){append32(out,0);continue;}if(t.value.size()<=4){out.insert(out.end(),t.value.begin(),t.value.end());for(std::size_t n=t.value.size();n<4;++n)out.push_back(0);}else{append32(out,dataStart+payload.size());payload.insert(payload.end(),t.value.begin(),t.value.end());if(payload.size()%2)payload.push_back(0);}}
 append32(out,0);verify(out.size()==dataStart,"IFD size");out.insert(out.end(),payload.begin(),payload.end());const auto begin=out.size();unsigned idx=0;for(const auto& [id,t]:tags){if(id==273){for(int j=0;j<4;++j)out[10+12*idx+8+j]=begin>>(j*8);break;}++idx;}
 double max=0;for(const auto& v:raw){verify(positive(v),"nonpositive synthetic camera response");for(double x:v)max=std::max(max,x);}
 for(int y=0;y<height;++y)for(int x=0;x<width;++x){int index=(y/80)*5+x/64;int c=(y%2==0&&x%2==0)?0:(y%2==1&&x%2==1)?2:1;append16(out,unsigned(std::llround(64+raw[index][c]*(65535-64)*.43/max)));}
 return out;
}
struct Scene{Profile profile;std::array<V,10> raw;};
Scene scene(double temperature,XY w,bool forward){Scene s;s.profile=synthetic();auto& p=s.profile;
 // A nontrivial diagonal calibration and analog balance verify the domains of
 // ForwardMatrix. This is a known artificial camera, not a fit to test data.
 if(forward){p.analog={1.1,.96,.91};p.lights[0].cc={.98,0,0,0,1.05,0,0,0,.93};p.lights[1].cc={.91,0,0,0,1.02,0,0,0,1.08};
  p.lights[0].fm=M{.65,.20,.11422,.20,.72,.08,.01,.08,.73521};p.lights[1].fm=M{.61,.24,.11422,.16,.76,.08,.02,.12,.68521};}
 const double g=std::clamp((1/temperature-1/6504.0)/(1/2856.0-1/6504.0),0.,1.);const M ab=diag(p.analog);
 const M e1=mul(mul(ab,p.lights[0].cc),p.lights[0].cm),e2=mul(mul(ab,p.lights[1].cc),p.lights[1].cm),e=mix(e1,e2,g);
 p.neutral=mul(e,xyz(w));const double scale=*std::max_element(p.neutral.begin(),p.neutral.end());for(double& v:p.neutral)v/=scale;
 if(!forward){const M m=mul(mul(e,cat(white50,xyz(w))),prophotoToXyz);for(int i=0;i<10;++i)s.raw[i]=mul(m,patches[i]);}
 else{const M f=mix(*p.lights[0].fm,*p.lights[1].fm,g);const M ind=mul(ab,mix(p.lights[0].cc,p.lights[1].cc,g));const V nref=mul(*inverse(ind),p.neutral);const M m=mul(mul(mul(ind,diag(nref)),*inverse(f)),prophotoToXyz);for(int i=0;i<10;++i)s.raw[i]=mul(m,patches[i]);}
 return s;
}
DecodeResult render(const std::vector<std::uint8_t>& d,WhiteBalanceMode wb){DecodeOptions o;o.whiteBalance=wb;o.admittedBytes=1200ULL*1024*1024;auto v=decodeFromBuffer(d.data(),d.size(),o);verify(v.ok,v.error.c_str());verify(v.width==width&&v.height==height,"fixture output size");return v;}
V sample(const DecodeResult& r,int i){V v{};int y0=(i/5)*80+25,x0=(i%5)*64+20;for(int y=y0;y<y0+20;++y)for(int x=x0;x<x0+20;++x)for(int c=0;c<3;++c)v[c]+=r.rgb[(y*width+x)*3+c]/400.;return v;}
double error(const DecodeResult& r) {const double scale=patches[0][1]/sample(r,0)[1];double e=0;for(int i=0;i<10;++i){const auto a=sample(r,i);for(int k=0;k<3;++k)e=std::max(e,std::abs(a[k]*scale-patches[i][k]));}return e;}
bool identical(const DecodeResult& a,const DecodeResult& b){return a.rgb.size()==b.rgb.size()&&std::memcmp(a.rgb.data(),b.rgb.data(),a.rgb.size()*sizeof(float))==0;}
}
int main(){try{
 // Calibrant A endpoint and a 4000 K interpolant. Planckian white for fixtures
 // keeps the tested CCT unambiguous; a separate daylight and off-locus control
 // proves conservative fallback rather than a universal recoloring.
 for(const auto& c:std::array<std::pair<double,bool>,3>{{{2856,false},{4000,false},{4000,true}}}) {
  auto s=scene(c.first,planck(c.first),c.second);auto data=fixture(s.profile,s.raw);const auto unchanged=data;
  auto p=profileFromDng(data.data(),data.size());verify(bool(p),"parse profile");auto solution=solve(*p);verify(bool(solution),"known supported profile");verify(solution->usedForward==c.second,"ForwardMatrix dispatch");verify(std::abs(solution->estimatedKelvin-c.first)<2,"as-shot neutral CCT");
  auto before=render(data,WhiteBalanceMode::AsShot);auto after=render(data,WhiteBalanceMode::CalibratedAsShot);
  std::cout<<"T="<<c.first<<" forward="<<c.second<<" legacy error="<<error(before)<<" calibrated="<<error(after)<<"\n";
  verify(error(after)<.0015&&error(after)<error(before),"end-to-end calibrated patch reference");verify(data==unchanged,"source bytes unchanged");
  auto reversed=fixture(s.profile,s.raw,true);auto rev=render(reversed,WhiteBalanceMode::CalibratedAsShot);verify(identical(after,rev),"swapped illumination order");
 }
 for(const auto& c:std::array<std::pair<double,XY>,3>{{{6504,XY{.3127,.3290}},{2400,planck(2400)},{3600,XY{.41,.43}}}}){auto s=scene(c.first,c.second,false);auto d=fixture(s.profile,s.raw);auto a=render(d,WhiteBalanceMode::AsShot),b=render(d,WhiteBalanceMode::CalibratedAsShot);verify(identical(a,b),"unsupported light preserves legacy");}
 auto s=scene(4000,planck(4000),false);for(auto d:{fixture(s.profile,s.raw,false,true),fixture(s.profile,s.raw,false,false,false)}){verify(!profileFromDng(d.data(),d.size()),"unsupported profile metadata");auto a=render(d,WhiteBalanceMode::AsShot),b=render(d,WhiteBalanceMode::CalibratedAsShot);verify(identical(a,b),"unsupported profile preserves legacy");}
 std::cout<<"All synthetic DNG illumination and compatibility controls passed\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
