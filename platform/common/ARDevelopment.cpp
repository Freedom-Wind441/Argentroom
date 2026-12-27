// SPDX-License-Identifier: GPL-3.0-or-later
#include "NativeDevelopment.h"
extern "C" {
int32_t ar_development_time_at(int32_t family,int32_t index){
    const auto* a=ar_development::times(family);
    return a&&index>=0&&index<int(a->size())?(*a)[index]:-1;
}
int32_t ar_development_standard(int32_t family){return ar_development_time_at(family,2);}
int32_t ar_development_stored(int32_t family,int32_t seconds){return ar_development::stored(family,seconds);}
int32_t ar_development_supported(int32_t family,const char* canonical){
    return canonical&&ar_development::supported(family,canonical)?1:0;
}
}
