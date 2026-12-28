// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef ARGENTROOM_HEIF_PROBE_H
#define ARGENTROOM_HEIF_PROBE_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define AR_HEIF_PROBE_VERSION 2
#define AR_HEIF_MAX_BYTES (128u * 1024u * 1024u)
enum ar_colour { AR_UNKNOWN, AR_SRGB, AR_DISPLAY_P3, AR_PQ, AR_HLG };
enum ar_gain { AR_NO_RECOGNIZED_MAP, AR_APPLE_AUX, AR_ISO_TMAP };
struct ar_heif {
    uint32_t primary_id, width, height; // ispe, before clap/irot. ID != ImageIO index.
    uint32_t gain_id;
    uint32_t aperture_width, aperture_height; // clean aperture before item transformations
    uint32_t icc_offset, icc_bytes; // bounded original ICC span; never a borrowed pointer
    uint8_t quarter_turns_ccw, transform_flags;
    uint8_t depth, grid, alpha, icc;
    uint16_t primaries, transfer, matrix;
    uint8_t full_range, has_nclx;
    enum ar_colour colour; // primary declaration only. ICC stays unknown.
    enum ar_gain gain;     // linked metadata, no claim about pixels/headroom
};

// Returns 1 for a supported structural receipt (possibly unknown colour).
// Returns 0 and clears the receipt on malformed/unsupported/unbounded input.
// Neither result authorizes SDR or HDR decoding. No external reads or retained pointers.
int ar_probe_heif(const uint8_t *bytes, size_t length, struct ar_heif *result);
// Necessary signal/alpha check for the independent SDR representation experiment.
// This is NOT sufficient proof of actual decoder precision, colour, or absent HDR.
int ar_heif_sdr_candidate(const struct ar_heif *result);
#ifdef __cplusplus
}
#endif
#endif
