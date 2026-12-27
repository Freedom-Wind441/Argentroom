// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../../lib/libraw/src/main/cpp/raw_exact_area_rows.h"
#include "../RawAreaCompaction.h"
#include <array>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>
namespace {
using argentroom::exact_area_rows::Result;
void check(bool yes){if(!yes){std::fputs("exact row reduction assertion failed\n",stderr);std::exit(1);}}
void parity(int w,int h,int nw,int nh){
    if(w==nw&&h==nh)return;
    std::vector<float> source(size_t(w)*h*3),output(size_t(nw)*nh*3),expect;
    uint32_t s=0xa7cdde;for(size_t i=0;i<source.size();++i){s=s*1664525u+1013904223u;source[i]=i%31==0?-0.f:(i%31==1?0x1p-149f:(i%31==2?-0x1p-120f:float(int32_t(s))/float(INT32_MAX)));}
    expect=source;check(ar_raw_area::compact(expect.data(),expect.size(),w,h,nw,nh)==ar_raw_area::Result::ok);
    int last=-1;
    auto loader=[&](int y,float* row,size_t n){check(n==size_t(w)*3&&y==last+1&&y<h);last=y;std::memcpy(row,source.data()+size_t(y)*n,n*sizeof(float));return true;};
    check(argentroom::exact_area_rows::reduce(output.data(),output.size(),w,h,nw,nh,loader,[](){return false;})==Result::ok);
    check(last==h-1);check(std::memcmp(output.data(),expect.data(),output.size()*sizeof(float))==0);
}
}
int main(){
    int n=0;for(int w=1;w<=15;++w)for(int h=1;h<=15;++h)for(int nw=1;nw<=w;++nw)for(int nh=1;nh<=h;++nh){if(w!=nw||h!=nh){parity(w,h,nw,nh);++n;}}
    for(auto d:{std::array<int,4>{8191,1,37,1},{1,8191,1,37},{3001,23,2999,23},{23,3001,23,2999},{4033,303,4032,302},{99,99,1,1}}){parity(d[0],d[1],d[2],d[3]);++n;}
    std::vector<float> out(3*4*3,17.f);
    auto loader=[](int y,float* p,size_t n){for(size_t i=0;i<n;++i)p[i]=y+float(i)*.001f;return true;};
    auto invalid=argentroom::exact_area_rows::reduce(out.data(),out.size(),7,11,8,4,loader,[](){return false;});check(invalid==Result::invalid);check(std::all_of(out.begin(),out.end(),[](float v){return v==17.f;}));
    for(int threshold:{1,2,3,4,5,6,7,8,9,10}){int left=threshold;
        check(argentroom::exact_area_rows::reduce(out.data(),out.size(),7,11,3,4,loader,[&](){return --left<=0;})==Result::cancelled);}
    int last=-1;auto failedLoader=[&](int y,float* p,size_t n){if(y==5)return false;last=y;return loader(y,p,n);};
    check(argentroom::exact_area_rows::reduce(out.data(),out.size(),7,11,3,4,failedLoader,[](){return false;})==Result::cancelled&&last==4);
    std::printf("PASS %d exact geometry reductions and exactly-once ordered real row access; 10 cancel boundaries, loader failure, invalid target\n",n);
}
