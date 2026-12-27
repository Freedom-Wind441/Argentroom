/* Argentroom portable native photo-development bridge. GPL-3.0-or-later.
 * A deliberately small C ABI shared by native Apple and HarmonyOS clients. */
#ifndef ARGENTROOM_AR_BRIDGE_H
#define ARGENTROOM_AR_BRIDGE_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ARContext ARContext;
typedef struct ARCancel ARCancel;

typedef struct {
    const char* film_id;        /* exact bundled profile identifier */
    const char* print_id;       /* NULL/empty uses film target print; slides scan directly */
    float film_ev;              /* negative exposure in stops */
    float print_ev;             /* paper exposure adjustment in stops */
    float halation_amount;      /* 0..4 */
    float headroom_ev;          /* 0..8; only stock-compatible halation uses it */
    int32_t fast;               /* 1 Fast / 0 Exact, CPU */
    int32_t grain;
    int32_t auto_exposure;
} AROptions;

typedef struct {
    uint8_t* rgba;
    int32_t width;
    int32_t height;
    size_t byte_count;
} ARImage;

/* Context owns an engine and its immutable bundled assets. Use one context per
 * serialized render service. Destroy only after all its renders have completed. */
ARContext* ar_create(const char* assets_directory);
void ar_destroy(ARContext* context);
void ar_default_options(AROptions* options);
ARCancel* ar_cancel_create(void);
void ar_cancel_request(ARCancel* cancel);
void ar_cancel_destroy(ARCancel* cancel);

/* Opaque sRGB RGBA8 input from platform's colour-managed image decoder.
 * The caller must flatten transparent pixels first. Returned RGBA8 is encoded
 * sRGB and owned by ARImage; ar_image_free releases it. Returns zero on success,
 * seven for cancellation, or the core's actual error code. No pixel fallback. */
int32_t ar_render(ARContext* context, const uint8_t* rgba, size_t byte_count,
                 int32_t width, int32_t height, const AROptions* options,
                 ARCancel* cancel, ARImage* output);
void ar_image_free(ARImage* image);
const char* ar_last_error(void);
#ifdef __cplusplus
}
#endif
#endif
