/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ARGENTROOM_DEVELOPMENT_H
#define ARGENTROOM_DEVELOPMENT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Only the existing fitted Film Lab process columns. Standard is stored
 * as zero, never exposed as a private asset ID or interpolated time. */
enum { AR_DEVELOPMENT_FILM=0, AR_DEVELOPMENT_PRINT=1 };
int32_t ar_development_time_at(int32_t family,int32_t index);
int32_t ar_development_standard(int32_t family);
int32_t ar_development_stored(int32_t family,int32_t seconds); /* -1 invalid */
int32_t ar_development_supported(int32_t family,const char* canonical);
#ifdef __cplusplus
}
#endif
#endif
