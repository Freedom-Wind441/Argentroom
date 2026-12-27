/* Native projection of an Android camera-project v1 manifest.
 * SPDX-License-Identifier: GPL-3.0-or-later
 * The caller MUST separately stream-verify both SHA-256 checks, exact original
 * length, file signature and final EOF before associating any edit with a
 * source. This API parses only the bounded JSON; it never opens a path. */
#ifndef ARGENTROOM_CAMERA_PROJECT_H
#define ARGENTROOM_CAMERA_PROJECT_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char source_name[129];
    char source_sha256[65];
    uint64_t source_bytes;
    int32_t is_raw;
    int32_t recipe_state; /* 0 original only, 1 reset, 2 edited */
    int32_t rotation; /* manual clockwise relative to original metadata */
    char film_id[101];
    char print_id[101];
    double film_ev, paper_ev, highlights, shadows, whites, blacks;
    double halation, headroom;
    int32_t auto_exposure, grain;
    int32_t raw_white_balance;
    double raw_temperature, raw_tint;
    char frame_format[101];
    double frame_fog,frame_leaks;
    /* All full Android recipes must be preserved separately. The portable
     * native subset must not be advertised as identical to their render. */
    int32_t crop_active;
    double crop_center_x,crop_center_y,crop_size_x,crop_size_y;
    int32_t has_unmapped_geometry,has_unmapped_masks,has_unmapped_stamp;
} ARCameraProjectInfo;

/* Validates schema/version, exact bounded source identity and the currently
 * supported mapping to native controls. Unrecognized advanced fields remain
 * present in the caller's original manifest (not silently reconstructed).
 * Returns 0 for validity; no publication or image decode is performed. */
int32_t ar_camera_project_manifest(const uint8_t* bytes,size_t length,ARCameraProjectInfo* output);
#ifdef __cplusplus
}
#endif
#endif
