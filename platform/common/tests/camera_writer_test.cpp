// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARCameraProjectWriter.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
using namespace ar::portable;
int main(int argc,char** argv) {
    if (argc!=5 && argc!=6) return 2;
    try {
        Input input{argv[1],argv[2],{}};
        if (argc==6) {
            std::ifstream file(argv[5],std::ios::binary);
            input.verifiedManifest=std::string(std::istreambuf_iterator<char>(file),{});
        }
        std::string kind=argv[4];
        Changes c;
        Policy p;
        int polls=0;
        if (kind=="a") {
            c.filmEV=1.25; c.paperEV=-1; c.highlights=-32; c.shadows=18;
            c.whites=7; c.blacks=-4; c.halation=.5; c.headroom=2;
            c.autoExposure=false; c.grain=true; c.customWB=CustomWB{4900,1.125};
            c.crop=Crop{true,.45,.55,.5,.375};
        } else if (kind=="b" || kind=="jpeg") {
            c.filmEV=-.75; c.paperEV=1; c.shadows=-12;
            c.crop=Crop{true,.62,.39,.35,.25};
        } else if (kind=="off") {
            c.crop=Crop{false,0,0,0,0};
        } else if (kind=="bad") {
            c.shadows=std::numeric_limits<double>::quiet_NaN();
        } else if (kind=="invalidCrop") {
            c.crop=Crop{true,.5,.5,0,.5};
        } else {
            c.filmEV=-1.5;
            if (kind=="cancel" || kind=="readback")
                p.cancelled=[&] { return ++polls==(kind=="cancel"?5:170); };
            else if (kind=="space") p.reserveBytes=UINT64_MAX;
            else if (kind!="ev") return 2;
        }
        auto r=derive(input,c,argv[3],p);
        std::cout<<r.parentSHA256<<" "<<r.sourceSHA256<<" "<<r.sourceBytes<<" "
                 <<r.packageSHA256<<" "<<r.bodySHA256<<" "<<r.packageBytes<<"\n";
        std::cout.write(r.parentManifest.data(),r.parentManifest.size());
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<"\n"; return 1;
    }
}
