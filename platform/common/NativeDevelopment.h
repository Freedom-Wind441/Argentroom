// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ARDevelopment.h"
#include <array>
#include <string>
#include <string_view>
namespace ar_development {
// Existing Android CinemaDevelopment.kt and licensed process columns.
// Never JSON generate/interpolate a chemistry curve at run time.
inline constexpr std::array<int32_t,5> film{240,300,390,540,720};
inline constexpr std::array<int32_t,5> paper{120,210,300,420,540};
inline const std::array<int32_t,5>* times(int32_t family){
    if(family==AR_DEVELOPMENT_FILM)return &film;
    if(family==AR_DEVELOPMENT_PRINT)return &paper;
    return nullptr;
}
inline std::string_view canonical(int32_t family){
    return family==AR_DEVELOPMENT_FILM?"lab_double_x":family==AR_DEVELOPMENT_PRINT?"lab_print_2302":"";
}
inline int32_t stored(int32_t family,int32_t seconds){
    const auto* a=times(family);if(!a)return -1;
    if(seconds==0||seconds==(*a)[2])return 0;
    for(int32_t value:*a)if(value==seconds)return seconds;
    return -1;
}
inline bool supported(int32_t family,std::string_view id){
    const auto name=canonical(family);return !name.empty()&&name==id;
}
inline std::string asset(int32_t family,std::string_view id,int32_t seconds){
    const int32_t time=stored(family,seconds);
    if(time<=0||!supported(family,id))return std::string(id);
    return std::string(id)+"_"+std::to_string(time)+"s";
}
}
