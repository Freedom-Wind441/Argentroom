// SPDX-License-Identifier: GPL-3.0-or-later
// Seeded, bounded input mutations. No codec calls for mutated data.
#include "heif_probe.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t state = 0xa030217u;
static uint32_t rnd(void) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}
static int check(const uint8_t *data, size_t n) {
    struct ar_heif out;
    memset(&out, 255, sizeof out);
    int ok = ar_probe_heif(data, n, &out);
    if (!ok) {
        const unsigned char zero[sizeof out] = {0};
        assert(!memcmp(&out, zero, sizeof out));
    } else {
        assert(out.primary_id && out.width && out.height && out.width <= 16384 &&
               out.height <= 16384);
        assert(out.width * out.height <= 64000000);
        assert(out.depth == 8 || out.depth == 10);
        assert(out.aperture_width && out.aperture_width <= out.width &&
               out.aperture_height && out.aperture_height <= out.height);
        assert(out.quarter_turns_ccw <= 3 && out.transform_flags <= 3);
        assert((out.icc_bytes != 0) == (out.icc != 0));
        if (out.icc) assert(out.icc_offset <= n && out.icc_bytes <= n - out.icc_offset &&
                           out.icc_bytes >= 132);
        if (ar_heif_sdr_candidate(&out)) assert(!out.alpha && !out.gain_id &&
            (out.colour == AR_SRGB || out.colour == AR_DISPLAY_P3 || out.icc));
        assert((out.gain_id != 0) == (out.gain != AR_NO_RECOGNIZED_MAP));
        assert(!out.colour || (out.has_nclx && !out.icc));
        assert(out.colour != AR_DISPLAY_P3 || (out.primaries == 12 && out.transfer == 13));
        assert(out.colour != AR_HLG || (out.depth == 10 && out.transfer == 18));
        assert(out.colour != AR_PQ || (out.depth == 10 && out.transfer == 16));
    }
    return ok;
}
int main(int argc, char **argv) {
    assert(argc > 1);
    unsigned mutations = 0, truncations = 0;
    assert(!check(NULL, 100));
    assert(!check((const uint8_t *)"x", AR_HEIF_MAX_BYTES + 1u));
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        assert(f && !fseek(f, 0, SEEK_END));
        long end = ftell(f);
        assert(end > 0 && end <= 2000000 && !fseek(f, 0, SEEK_SET));
        size_t n = (size_t)end;
        uint8_t *d = malloc(n);
        assert(d && fread(d, 1, n, f) == n && check(d, n));
        fclose(f);
        if (n < 10000)
            for (size_t len = 0; len < n; len++) {
                uint8_t *prefix = malloc(len + 1);
                assert(prefix);
                memcpy(prefix + 1, d, len);
                assert(!check(prefix + 1, len));
                free(prefix);
                ++truncations;
            }
        for (unsigned j = 0; j < 6000; j++) {
            size_t at = rnd() % n;
            if (n > 10000) {
                size_t edge = rnd() % 4096;
                at = (j % 2) ? edge : n - 1 - edge;
            }
            size_t len = 1 + rnd() % 8;
            if (len > n - at)
                len = n - at;
            uint8_t original[8];
            memcpy(original, d + at, len);
            switch (rnd() % 3) {
            case 0:
                d[at] ^= (uint8_t)(1u << (rnd() % 8));
                break;
            case 1:
                memset(d + at, rnd() % 2 ? 255 : 0, len);
                break;
            default:
                for (size_t k = 0; k < len; k++)
                    d[at + k] = (uint8_t)rnd();
                break;
            }
            check(d, j % 7 ? n : rnd() % n);
            ++mutations;
            memcpy(d + at, original, len);
        }
        free(d);
    }
    printf("PASS %d seeds, %u mutations, %u exhaustive short-file prefix rejects\n", argc - 1,
           mutations, truncations);
}
