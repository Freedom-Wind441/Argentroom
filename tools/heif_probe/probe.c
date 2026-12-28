// SPDX-License-Identifier: GPL-3.0-or-later
#include "heif_probe.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f)
        return 2;
    long n = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    if (n < 0 || n > AR_HEIF_MAX_BYTES || fseek(f, 0, SEEK_SET)) {
        fclose(f);
        return 2;
    }
    uint8_t *buf = malloc((size_t)n + 1);
    int complete = buf && fread(buf, 1, (size_t)n, f) == (size_t)n && fgetc(f) == EOF && !ferror(f);
    if (fclose(f) || !complete) {
        free(buf);
        return 2;
    }
    struct ar_heif r;
    int ok = ar_probe_heif(buf, (size_t)n, &r);
    free(buf);
    if (!ok) {
        puts("reject");
        return 1;
    }
    const char *colours[] = {"unknown", "srgb", "display-p3", "pq", "hlg"};
    const char *gains[] = {"unrecognized-or-absent", "apple-aux", "iso-tmap"};
    printf("id=%u grid=%u ispe=%ux%u depth=%u colour=%s icc=%u nclx=%u/%u/%u/%u alpha=%u gain=%s "
           "gain_id=%u aperture=%ux%u turns=%u transforms=%u icc_span=%u/%u sdr_candidate=%d\n",
           r.primary_id, r.grid, r.width, r.height, r.depth, colours[r.colour], r.icc, r.primaries,
           r.transfer, r.matrix, r.full_range, r.alpha, gains[r.gain], r.gain_id, r.aperture_width, r.aperture_height, r.quarter_turns_ccw, r.transform_flags,
           r.icc_offset, r.icc_bytes, ar_heif_sdr_candidate(&r));
    return 0;
}
