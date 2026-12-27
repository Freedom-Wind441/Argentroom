// SPDX-License-Identifier: GPL-3.0-or-later
#include "ARCameraProjectWriter.hpp"
#include "ARCameraProject.h"
#include "profiles/json_min.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <locale>
#include <limits>
#include <map>
#include <new>
#include <sstream>
#include <stdexcept>
namespace ar::portable {
namespace {
using spk::json::Parser;
using spk::json::Value;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
ARCameraProjectInfo inspect(const std::string& s){
    ARCameraProjectInfo info{};
    check(!ar_camera_project_manifest(reinterpret_cast<const uint8_t*>(s.data()),s.size(),&info),"invalid manifest");
    check(info.recipe_state==2,"requires an edited Android recipe");
    return info;
}
std::string number(double value,double lo,double hi) {
    check(std::isfinite(value) && value>=lo && value<=hi,"edit out of bounds");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;
    return out.str();
}
// Replace only explicitly targeted value tokens. Never round-trip unrelated
// numbers through double, re-escape strings or search for keys by substring.
std::string editTokens(const std::string& s,const ARCameraProjectInfo& info,const Changes& c) {
    Parser::Spans spans;
    auto root=Parser(s,Parser::Document::PortableCameraProject).parse(&spans);
    const auto& r=root->at("recipe");
    const auto& cam=r.at("camera");
    const auto& hal=r.at("halation");
    std::map<size_t,std::pair<size_t,std::string>> patches;
    auto set=[&](const Value& node,std::string text) {
        auto [start,end]=spans.at(&node);
        patches.emplace(start,std::make_pair(end,std::move(text)));
    };
    auto flag=[&](const Value& node,bool b) { set(node,b?"true":"false"); };
    if (c.filmEV) set(cam.at("exposureCompensationEv"),number(*c.filmEV,-8,8));
    if (c.paperEV) {
        check(std::abs(*c.paperEV)<=8,"paper EV");
        set(r.at("enlarger").at("printExposure"),number(std::exp2(*c.paperEV),1./256,256));
    }
    if (c.highlights) set(cam.at("toneHighlights"),number(*c.highlights,-100,100));
    if (c.shadows) set(cam.at("toneShadows"),number(*c.shadows,-100,100));
    if (c.whites) set(cam.at("toneWhites"),number(*c.whites,-100,100));
    if (c.blacks) set(cam.at("toneBlacks"),number(*c.blacks,-100,100));
    if (c.autoExposure) flag(cam.at("autoExposure"),*c.autoExposure);
    if (c.grain) flag(r.at("grain").at("active"),*c.grain);
    if (c.halation) {
        // Do not turn on the whole scattering/halation block implicitly.
        check(hal.at("active").boolean,"inactive halation");
        set(hal.at("halationAmount"),number(*c.halation,0,4));
    }
    if (c.headroom) {
        check(hal.at("headroomRev").as_number()==1,"legacy headroom");
        set(hal.at("headroomEv"),number(*c.headroom,0,8));
    }
    if (c.customWB) {
        check(info.is_raw,"RAW WB on JPEG");
        const auto& raw=r.at("raw");
        set(raw.at("whiteBalance"),"\"CUSTOM\"");
        set(raw.at("temperature"),number(c.customWB->kelvin,1000,12000));
        set(raw.at("tint"),number(c.customWB->tint,.2,1.8));
    }
    if (c.crop) {
        check(!info.has_unmapped_geometry && !info.has_unmapped_masks && !info.has_unmapped_stamp,
              "unsupported crop space");
        const auto& input=r.at("input");
        const auto& crop=*c.crop;
        flag(input.at("crop"),crop.enabled);
        if (crop.enabled) {
            auto pair=[](double x,double y,double lo) {
                return "["+number(x,lo,1)+","+number(y,lo,1)+"]";
            };
            set(input.at("cropCenter"),pair(crop.centerX,crop.centerY,0));
            set(input.at("cropSize"),pair(crop.sizeX,crop.sizeY,.00001));
        }
    }
    std::string result;
    size_t cursor=0;
    for (const auto& [start,patch]:patches) {
        result.append(s,cursor,start-cursor);
        result+=patch.second;
        cursor=patch.first;
    }
    result.append(s,cursor);
    check(s!=result,"no change");
    // Leave room for the Android working recipe envelope, separate from
    // the v1 header limit. Strict Android validation remains authoritative.
    check(result.size()<=(4u<<20)-32768,"working recipe size");
    inspect(result);
    return result;
}
}
std::string editManifest(const std::string& original,const Changes& changes){
    return editTokens(original,inspect(original),changes);
}
}
extern "C" {
int32_t ar_camera_project_edit_manifest(const uint8_t* original,size_t length,const ARProjectEdits* e,AREditedManifest* out){
    if(!out)return 1;
    *out={};
    if(!original||!length||length>(4u<<20)+32768||!e||!e->mask||(e->mask&~AR_PROJECT_EDIT_ALL))return 1;
    try{
        ar::portable::Changes c;
        if(e->mask&AR_PROJECT_EDIT_FILM_EV)c.filmEV=e->film_ev;
        if(e->mask&AR_PROJECT_EDIT_PAPER_EV)c.paperEV=e->paper_ev;
        if(e->mask&AR_PROJECT_EDIT_HIGHLIGHTS)c.highlights=e->highlights;
        if(e->mask&AR_PROJECT_EDIT_SHADOWS)c.shadows=e->shadows;
        if(e->mask&AR_PROJECT_EDIT_WHITES)c.whites=e->whites;
        if(e->mask&AR_PROJECT_EDIT_BLACKS)c.blacks=e->blacks;
        if(e->mask&AR_PROJECT_EDIT_HALATION)c.halation=e->halation;
        if(e->mask&AR_PROJECT_EDIT_HEADROOM)c.headroom=e->headroom;
        auto flag=[](int32_t x){if(x!=0&&x!=1)throw std::runtime_error("invalid edit flag");return x!=0;};
        if(e->mask&AR_PROJECT_EDIT_GRAIN)c.grain=flag(e->grain);
        if(e->mask&AR_PROJECT_EDIT_AUTO_EXPOSURE)c.autoExposure=flag(e->auto_exposure);
        if(e->mask&AR_PROJECT_EDIT_RAW_WB)c.customWB=ar::portable::CustomWB{e->raw_temperature,e->raw_tint};
        if(e->mask&AR_PROJECT_EDIT_CROP)c.crop=ar::portable::Crop{flag(e->crop_active),e->crop_center_x,e->crop_center_y,e->crop_size_x,e->crop_size_y};
        const std::string edited=ar::portable::editManifest(std::string(reinterpret_cast<const char*>(original),length),c);
        auto* memory=static_cast<uint8_t*>(std::malloc(edited.size()));
        if(!memory)return 2;
        std::memcpy(memory,edited.data(),edited.size());
        out->bytes=memory;out->length=edited.size();return 0;
    }catch(const std::bad_alloc&){return 2;}catch(...){return 1;}
}
void ar_camera_project_edited_manifest_free(AREditedManifest* output){
    if(output){std::free(output->bytes);*output={};}
}
}
