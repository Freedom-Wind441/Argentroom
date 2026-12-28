// SPDX-License-Identifier: GPL-3.0-or-later
#include "heif_probe.h"
#include <stdlib.h>
#include <string.h>

enum { ITEMS = 512, PROPS = 1024, BOXES = 4096, EDGE = 16384, PIXELS = 64000000 };
typedef struct {
    const uint8_t *p;
    size_t n;
} Span;
typedef struct {
    Span type, data;
} Box;
#define IS(s, str) ((s).n == sizeof(str) - 1 && !memcmp((s).p, str, sizeof(str) - 1))
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            return 0;                                                                              \
    } while (0)
#define ONCE(dst, src)                                                                             \
    do {                                                                                           \
        CHECK(!(dst).p);                                                                           \
        (dst) = (src);                                                                             \
    } while (0)

typedef struct {
    Span type, payload, dimg, colour, aux, config, aperture;
    uint32_t id, w, h, master, thumb;
    unsigned codedPixels, hidden, associated, children, depth, channels, chroma, tile, transforms;
    unsigned video, range, cp, tr, mc, turn;
    uint32_t aperture_w, aperture_h;
} Item;
typedef struct {
    Span file, media, idat;
    Box props[PROPS + 1];
    Item items[ITEMS];
    unsigned boxes, count, properties, refSize, tmapBrand;
    uint32_t primary, alternative;
} Parser;

static uint64_t readn(Span *s, unsigned n) {
    if (n > s->n || n > 8) {
        s->n = 0;
        s->p = NULL;
        return 0;
    }
    uint64_t v = 0;
    while (n--) {
        v = (v << 8) | *s->p++;
        --s->n;
    }
    return v;
}
static int done(Span s) {
    return s.p && !s.n;
}
static uint32_t u(Span *s, unsigned n) {
    return (uint32_t)readn(s, n);
}
static int box(Parser *p, Span *s, Box *b) {
    CHECK(++p->boxes <= BOXES && s->n >= 8);
    uint64_t n = u(s, 4);
    b->type = (Span){s->p, 4};
    u(s, 4);
    unsigned header = 8;
    if (n == 1) {
        n = readn(s, 8);
        header = 16;
    }
    CHECK(s->p && n >= header && n - header <= s->n);
    b->data = (Span){s->p, (size_t)(n - header)};
    s->p += b->data.n;
    s->n -= b->data.n;
    return 1;
}
static Item *lookup(Parser *p, uint32_t id) {
    for (unsigned i = 0; i < p->count; i++)
        if (p->items[i].id == id)
            return p->items + i;
    return NULL;
}
static int dimensions(uint32_t w, uint32_t h) {
    return w && h && w <= EDGE && h <= EDGE && w * h <= PIXELS;
}
static int info(Parser *p, Span s) {
    unsigned v = u(&s, 1);
    CHECK(v <= 1 && !u(&s, 3));
    unsigned count = u(&s, v ? 4 : 2);
    CHECK(count && count <= ITEMS);
    while (count--) {
        Box b;
        CHECK(box(p, &s, &b) && IS(b.type, "infe"));
        Span a = b.data;
        v = u(&a, 1);
        CHECK(v == 2 || v == 3);
        Item *it = p->items + p->count;
        it->hidden = u(&a, 3);
        it->id = u(&a, v == 2 ? 2 : 4);
        CHECK(it->hidden <= 1 && it->id && !lookup(p, it->id) && !u(&a, 2) && a.n >= 5);
        it->type = (Span){a.p, 4};
        u(&a, 4);
        CHECK(a.p[a.n - 1] == 0);
        if (IS(it->type, "mime")) {
            const uint8_t *end = memchr(a.p, 0, a.n);
            CHECK(end && end < a.p + a.n - 1);
        } else {
            CHECK(IS(it->type, "hvc1") || IS(it->type, "grid") || IS(it->type, "tmap") ||
                  IS(it->type, "Exif"));
            CHECK(!memchr(a.p, 0, a.n - 1));
        }
        ++p->count;
    }
    return done(s);
}
static int widthOK(unsigned k) {
    return k == 0 || k == 4 || k == 8;
}
static int locations(Parser *p, Span s) {
    unsigned v = u(&s, 1);
    CHECK(v <= 2 && !u(&s, 3));
    unsigned a = u(&s, 1), b = u(&s, 1);
    unsigned off = a >> 4, len = a & 15, base = b >> 4;
    CHECK(widthOK(off) && len && widthOK(len) && widthOK(base) && !(b & 15));
    CHECK(u(&s, v == 2 ? 4 : 2) == p->count);
    for (unsigned i = 0; i < p->count; ++i) {
        Item *it = lookup(p, u(&s, v == 2 ? 4 : 2));
        unsigned method = v ? u(&s, 2) : 0;
        CHECK(it && !it->payload.p && method <= 1 && !u(&s, 2));
        Span bounds = method ? p->idat : p->media;
        CHECK(bounds.p);
        size_t low = method ? 0 : (size_t)(bounds.p - p->file.p);
        uint64_t start = readn(&s, base);
        CHECK(u(&s, 2) == 1); // single, nonempty local extent
        uint64_t delta = readn(&s, off), size = readn(&s, len);
        CHECK(s.p && start <= p->file.n && delta <= p->file.n);
        start += delta;
        CHECK(start >= low && start - low <= bounds.n && size && size <= bounds.n - (start - low));
        Span sub = {bounds.p + (size_t)(start - low), (size_t)size};
        for (unsigned j = 0; j < p->count; ++j) {
            Span prev = p->items[j].payload;
            CHECK(!prev.p || prev.p + prev.n <= sub.p || sub.p + sub.n <= prev.p);
        }
        it->payload = sub;
    }
    return done(s);
}
static int references(Parser *p, Span s) {
    if (!s.p)
        return 1;
    unsigned v = u(&s, 1);
    CHECK(v <= 1 && !u(&s, 3));
    unsigned k = p->refSize = v ? 4 : 2;
    unsigned edges = 0;
    while (s.n) {
        Box b;
        CHECK(box(p, &s, &b));
        Span a = b.data;
        Item *it = lookup(p, u(&a, k));
        unsigned n = u(&a, 2);
        CHECK(it && n && n <= ITEMS && a.n == k * n && (edges += n) <= 2048);
        if (IS(b.type, "dimg")) {
            CHECK(IS(it->type, "grid") || IS(it->type, "tmap"));
            ONCE(it->dimg, a);
            it->children = n;
        } else
            CHECK(n == 1);
        for (unsigned j = 0; j < n; j++) {
            Item *to = lookup(p, u(&a, k));
            CHECK(to && to != it);
            if (IS(b.type, "auxl")) {
                CHECK(!it->master);
                it->master = to->id;
            } else if (IS(b.type, "thmb")) {
                CHECK(!it->thumb);
                it->thumb = to->id;
            } else if (IS(b.type, "cdsc")) {
                CHECK(IS(it->type, "mime") || IS(it->type, "Exif"));
            } else if (IS(b.type, "dimg")) {
                if (IS(it->type, "grid")) {
                    CHECK(IS(to->type, "hvc1") && !to->tile);
                    to->tile = 1;
                }
            } else
                return 0;
        }
    }
    return done(s);
}

// Narrow HEVC still-image subset. Inspect the SPS through the colour description,
// and the IDs linking the slice to PPS/SPS. No entropy decoding or rendering.
typedef struct {
    uint8_t rbsp[2048];
    unsigned n, pos;
    int ok;
} Bits;
static int rbsp(Bits *b, Span s, int prefix) {
    CHECK(s.n && (prefix || s.n <= sizeof b->rbsp));
    b->pos = b->n = 0;
    b->ok = 1;
    unsigned zeros = 0;
    for (size_t i = 0; i < s.n && b->n < sizeof b->rbsp; i++) {
        unsigned x = s.p[i];
        if (zeros == 2) {
            if (x == 3) {
                CHECK(i + 1 < s.n && s.p[i + 1] <= 3);
                zeros = 0;
                continue;
            }
            CHECK(x > 2);
        }
        zeros = x ? 0 : zeros + 1;
        b->rbsp[b->n++] = (uint8_t)x;
        if (prefix && b->n >= 8)
            break;
    }
    return 1;
}
static unsigned bits(Bits *b, unsigned n) {
    if (n > b->n * 8 - b->pos) {
        b->ok = 0;
        return 0;
    }
    unsigned x = 0;
    while (n--) {
        unsigned i = b->pos++;
        x = (x << 1) | ((b->rbsp[i / 8] >> (7 - i % 8)) & 1u);
    }
    return x;
}
static unsigned ue(Bits *b) {
    unsigned n = 0;
    while (b->ok && !bits(b, 1))
        if (++n > 24) {
            b->ok = 0;
            return 0;
        }
    return ((1u << n) - 1) + bits(b, n);
}
static int sps(Item *it, Bits *b) {
    CHECK(bits(b, 8) == 1); // VPS 0, one sublayer, temporal nesting
    for (unsigned i = 0; i < 12; ++i)
        bits(b, 8);
    CHECK(!ue(b) && ue(b) == it->chroma);
    if (it->chroma == 3)
        CHECK(!bits(b, 1));
    unsigned w = ue(b), h = ue(b);
    CHECK(dimensions(w, h));
    it->codedPixels = w * h;
    if (bits(b, 1)) {
        unsigned x = ue(b), right = ue(b), y = ue(b), bottom = ue(b);
        unsigned dx = (x + right) * ((it->chroma == 1 || it->chroma == 2) ? 2 : 1);
        unsigned dy = (y + bottom) * (it->chroma == 1 ? 2 : 1);
        CHECK(dx < w && dy < h);
        w -= dx;
        h -= dy;
    }
    CHECK(w == it->w && h == it->h && ue(b) + 8 == it->depth && ue(b) + 8 == it->depth);
    CHECK(ue(b) <= 12); // log2_max_pic_order_cnt_lsb_minus4
    bits(b, 1);
    for (unsigned i = 0; i < 9; ++i)
        ue(b); // ordering, block and transform sizes
    if (bits(b, 1))
        CHECK(!bits(b, 1)); // custom scaling lists unsupported
    bits(b, 2);
    CHECK(!bits(b, 1)); // PCM
    unsigned sets = ue(b);
    CHECK(sets <= 4);
    for (unsigned i = 0; i < sets; i++) {
        if (i)
            CHECK(!bits(b, 1)); // predicted RPS
        unsigned neg = ue(b), pos = ue(b);
        CHECK(neg + pos <= 16);
        for (unsigned j = 0; j < neg + pos; ++j) {
            ue(b);
            bits(b, 1);
        }
    }
    if (bits(b, 1))
        CHECK(!ue(b)); // long-term refs
    bits(b, 2);
    if (bits(b, 1)) { // VUI
        if (bits(b, 1) && bits(b, 8) == 255) {
            bits(b, 16);
            bits(b, 16);
        }
        if (bits(b, 1))
            bits(b, 1);
        if (bits(b, 1)) {
            bits(b, 3);
            it->video = 1;
            it->range = bits(b, 1);
            if (bits(b, 1)) {
                it->video = 2;
                it->cp = bits(b, 8);
                it->tr = bits(b, 8);
                it->mc = bits(b, 8);
            }
        }
    }
    return b->ok && b->pos < b->n * 8;
}
static int nal(Span *s, unsigned lengthBytes, unsigned type, Bits *b) {
    size_t n = u(s, lengthBytes);
    CHECK(n >= 3 && n <= s->n && s->p[0] == type * 2 && s->p[1] == 1);
    Span r = {s->p + 2, n - 2};
    s->p += n;
    s->n -= n;
    return rbsp(b, r, type < 32);
}
static int hevc(Item *it) {
    Span s = it->config;
    CHECK(s.n >= 23 && s.n <= 8192 && s.p[0] == 1 && (s.p[16] & 252) == 252 &&
          (s.p[17] & 248) == 248 && s.p[17] == s.p[18]);
    it->chroma = s.p[16] & 3;
    unsigned depth = 8 + (s.p[17] & 7);
    CHECK((depth == 8 || depth == 10) && (!it->depth || it->depth == depth));
    CHECK(!it->channels || it->channels == (it->chroma ? 3u : 1u));
    it->depth = depth;
    CHECK((s.p[21] & 3) == 3 && s.p[22] == 3);
    s.p += 23;
    s.n -= 23;
    Bits b;
    for (unsigned t = 32; t <= 34; t++) {
        CHECK((u(&s, 1) & 63) == t && u(&s, 2) == 1 && nal(&s, 2, t, &b));
        if (t == 32)
            CHECK(b.n >= 12 && !bits(&b, 4));
        if (t == 33)
            CHECK(sps(it, &b));
        if (t == 34)
            CHECK(b.n >= 3 && !ue(&b) && !ue(&b) && b.ok);
    }
    CHECK(done(s));
    s = it->payload;
    CHECK(s.n >= 8);
    unsigned slice = s.p[4] >> 1;
    CHECK((slice == 19 || slice == 20) && nal(&s, 4, slice, &b) && done(s));
    CHECK(bits(&b, 1));
    bits(&b, 1);
    return ue(&b) == 0 && b.ok;
}

static int property(Item *it, Box b) {
    Span a = b.data;
    if (IS(b.type, "ispe")) {
        CHECK(!it->w && !u(&a, 4));
        it->w = u(&a, 4);
        it->h = u(&a, 4);
        CHECK(dimensions(it->w, it->h));
    } else if (IS(b.type, "pixi")) {
        CHECK(!it->depth && !u(&a, 4));
        it->channels = u(&a, 1);
        CHECK((it->channels == 1 || it->channels == 3) && a.n == it->channels);
        it->depth = a.p[0];
        CHECK(it->depth == 8 || it->depth == 10);
        while (a.n)
            CHECK(u(&a, 1) == it->depth);
    } else if (IS(b.type, "irot") || IS(b.type, "imir")) {
        unsigned flag = IS(b.type, "irot") ? 1 : 2;
        unsigned value = u(&a, 1);
        CHECK(!(it->transforms & flag) && value <= (flag == 1 ? 3u : 1u));
        if (flag == 1) it->turn = value;
        it->transforms |= flag;
    } else if (IS(b.type, "clap")) {
        CHECK(a.n == 32);
        ONCE(it->aperture, a);
        return 1;
    } else if (IS(b.type, "colr")) {
        CHECK(a.n >= 4 && a.n <= 1048580);
        Span type = {a.p, 4};
        u(&a, 4);
        if (IS(type, "nclx"))
            CHECK(a.n == 7 && !(a.p[6] & 127));
        else {
            CHECK((IS(type, "prof") || IS(type, "rICC")) && a.n >= 132);
            size_t n = a.n;
            CHECK(u(&a, 4) == n && !memcmp(a.p + 32, "acsp", 4));
        }
        ONCE(it->colour, b.data);
        return 1;
    } else if (IS(b.type, "auxC")) {
        CHECK(!u(&a, 4) && a.n && a.n <= 128 && !a.p[a.n - 1]);
        --a.n;
        ONCE(it->aux, a);
        return 1;
    } else if (IS(b.type, "hvcC")) {
        ONCE(it->config, a);
        return 1;
    } else
        return 0;
    return done(a);
}
static int properties(Parser *p, Span s) {
    Box b;
    CHECK(box(p, &s, &b) && IS(b.type, "ipco"));
    Span co = b.data;
    while (co.n) {
        CHECK(p->properties < PROPS && box(p, &co, &p->props[++p->properties]));
    }
    CHECK(box(p, &s, &b) && IS(b.type, "ipma") && done(s));
    Span a = b.data;
    unsigned v = u(&a, 1), flags = u(&a, 3), n = u(&a, 4);
    CHECK(v <= 1 && flags <= 1 && n <= p->count);
    unsigned mask = flags ? 32767 : 127;
    uint32_t last = 0;
    for (unsigned i = 0; i < n; i++) {
        Item *it = lookup(p, u(&a, v ? 4 : 2));
        CHECK(it && it->id > last && !it->associated);
        last = it->id;
        it->associated = 1;
        unsigned num = u(&a, 1);
        CHECK(num && num <= 16);
        while (num--) {
            unsigned entry = u(&a, 1 + flags), id = entry & mask;
            CHECK(id && id <= p->properties);
            Box prop = p->props[id];
            CHECK(!IS(prop.type, "hvcC") || entry > mask);
            CHECK(property(it, prop));
        }
    }
    return done(a);
}

static int64_t signed32(uint32_t x) {
    return x <= INT32_MAX ? (int64_t)x : (int64_t)x - INT64_C(4294967296);
}
static int crop(Item *it) {
    Span a = it->aperture;
    it->aperture_w = it->w;
    it->aperture_h = it->h;
    if (!a.p)
        return 1;
    unsigned size[2] = {it->w, it->h};
    for (unsigned i = 0; i < 2; i++) {
        unsigned n = u(&a, 4), d = u(&a, 4);
        CHECK(n && d && !(n % d) && n / d <= size[i]);
        if (i == 0) it->aperture_w = n / d;
        else it->aperture_h = n / d;
        size[i] -= n / d;
    }
    for (unsigned i = 0; i < 2; i++) {
        int64_t offset = 2 * signed32(u(&a, 4));
        int64_t denom = u(&a, 4);
        CHECK(denom && offset % denom == 0);
        int64_t origin = size[i] + offset / denom;
        CHECK(origin >= 0 && origin <= 2 * (int64_t)size[i] && !(origin % 2));
    }
    return done(a);
}
static int compatible(Item *it, Span colour) {
    if (!colour.p || memcmp(colour.p, "nclx", 4) || !it->video)
        return 1;
    u(&colour, 4);
    unsigned cp = u(&colour, 2), tr = u(&colour, 2), mc = u(&colour, 2);
    CHECK(it->range == (u(&colour, 1) >> 7));
    if (it->video == 2) {
        CHECK((it->cp == 2 || it->cp == cp) && (it->tr == 2 || it->tr == tr) &&
              (it->mc == 2 || it->mc == mc));
    }
    return done(colour);
}
static int grid(Parser *p, Item *it) {
    Span s = it->payload, refs = it->dimg;
    CHECK(!u(&s, 1));
    unsigned flags = u(&s, 1), rows = 1 + u(&s, 1), cols = 1 + u(&s, 1);
    unsigned k = flags ? 4 : 2;
    CHECK(flags <= 1 && rows * cols == it->children && it->children);
    CHECK(u(&s, k) == it->w && u(&s, k) == it->h && done(s));
    Item *first = NULL;
    while (refs.n) {
        Item *tile = lookup(p, u(&refs, p->refSize));
        CHECK(tile && tile->tile && tile->depth == it->depth &&
              (tile->chroma ? 3u : 1u) == it->channels);
        if (!first)
            first = tile;
        CHECK(tile->w == first->w && tile->h == first->h && tile->chroma == first->chroma);
        CHECK(!tile->colour.p || tile->colour.p == it->colour.p);
        CHECK(compatible(tile, it->colour));
    }
    CHECK(first && (cols - 1) * first->w < it->w && cols * first->w >= it->w);
    CHECK((rows - 1) * first->h < it->h && rows * first->h >= it->h);
    return (uint64_t)first->w * first->h * it->children <= 80000000;
}
static int tone(Span s) {
    CHECK(!u(&s, 1) && !u(&s, 2) && !u(&s, 2));
    unsigned flags = u(&s, 1), channels = (flags & 128) ? 3 : 1;
    CHECK(!(flags & 63) && s.n == 16 + 40 * channels);
    for (unsigned i = 0; i < 2; ++i) {
        u(&s, 4);
        CHECK(u(&s, 4));
    }
    for (unsigned i = 0; i < channels; ++i) {
        int64_t min = signed32(u(&s, 4)), minD = u(&s, 4);
        int64_t max = signed32(u(&s, 4)), maxD = u(&s, 4);
        CHECK(minD && maxD && min * maxD <= max * minD);
        CHECK(u(&s, 4) && u(&s, 4)); // nonzero gamma
        for (unsigned j = 0; j < 2; j++) {
            u(&s, 4);
            CHECK(u(&s, 4));
        }
    }
    return done(s);
}
static int isImage(Item *it) {
    return IS(it->type, "grid") || IS(it->type, "hvc1");
}
static int classify(Parser *p, struct ar_heif *r) {
    Item *base = lookup(p, p->primary);
    CHECK(base && isImage(base) && !base->hidden && !base->tile && !base->master && !base->thumb &&
          !base->aux.p && base->channels == 3);
    Item *map = NULL, *derived = NULL;
    uint64_t pixels = 0;
    for (unsigned i = 0; i < p->count; i++) {
        Item *it = p->items + i;
        if (IS(it->type, "Exif") || IS(it->type, "mime")) {
            CHECK(!it->associated && !it->master && !it->thumb);
            continue;
        }
        CHECK(it->w && crop(it));
        if (IS(it->type, "tmap")) {
            CHECK(!derived && !it->master && !it->thumb && !it->aux.p && !it->config.p &&
                  it->w == base->w && it->h == base->h && it->children == 2 && tone(it->payload));
            Span refs = it->dimg;
            CHECK(u(&refs, p->refSize) == base->id);
            map = lookup(p, u(&refs, p->refSize));
            CHECK(map && isImage(map) && !map->tile && !map->thumb && map != base && done(refs));
            derived = it;
            continue;
        }
        CHECK(it->tile || it->depth);
        if (IS(it->type, "hvc1")) {
            CHECK(hevc(it) && compatible(it, it->colour));
            pixels += it->codedPixels;
            CHECK(pixels <= 128000000);
        } else
            CHECK(!it->config.p);
        if (it->tile)
            CHECK(!it->thumb && !it->master && !it->aperture.p && !it->transforms);
        if (it->thumb)
            CHECK(it->thumb == base->id && !it->master);
        CHECK((it->master != 0) == (it->aux.p != NULL));
        if (it->master)
            CHECK(it->master == base->id);
    }
    CHECK(!!derived == !!p->tmapBrand && (derived ? derived->id : 0) == p->alternative);
    for (unsigned i = 0; i < p->count; i++) {
        Item *it = p->items + i;
        if (IS(it->type, "grid"))
            CHECK(grid(p, it));
        if (isImage(it) && it->hidden)
            CHECK(it->tile || it->master || it->thumb || it == map);
        if (!it->master)
            continue;
        if (IS(it->aux, "urn:mpeg:hevc:2015:auxid:1") ||
            IS(it->aux, "urn:mpeg:mpegB:cicp:systems:auxiliary:alpha")) {
            CHECK(!r->alpha && it != map && it->channels == 1 && it->w == base->w &&
                  it->h == base->h);
            r->alpha = 1;
        } else if (IS(it->aux, "urn:com:apple:photo:2020:aux:hdrgainmap")) {
            CHECK(!map && it->channels == 1);
            map = it;
        } else {
            CHECK(derived && it == map && IS(it->aux, "urn:com:samsung:photo:2024:aux:hdrgainmap"));
        }
    }
    if (map) {
        CHECK(map->w <= base->w && map->h <= base->h);
        r->gain_id = map->id;
        r->gain = derived ? AR_ISO_TMAP : AR_APPLE_AUX;
    }
    r->primary_id = base->id;
    r->width = base->w;
    r->height = base->h;
    r->depth = (uint8_t)base->depth;
    r->aperture_width = base->aperture_w;
    r->aperture_height = base->aperture_h;
    r->quarter_turns_ccw = (uint8_t)base->turn;
    r->transform_flags = (uint8_t)base->transforms;
    r->grid = IS(base->type, "grid");
    Span col = base->colour;
    if (!col.p)
        return 1;
    if (memcmp(col.p, "nclx", 4)) {
        r->icc = 1;
        // The colour property is a bounded span into the same input.
        // Expose only its validated ICC byte range for independent decoder comparison.
        r->icc_offset = (uint32_t)(col.p + 4 - p->file.p);
        r->icc_bytes = (uint32_t)(col.n - 4);
        return 1;
    }
    u(&col, 4);
    r->has_nclx = 1;
    r->primaries = (uint16_t)u(&col, 2);
    r->transfer = (uint16_t)u(&col, 2);
    r->matrix = (uint16_t)u(&col, 2);
    r->full_range = (uint8_t)(u(&col, 1) >> 7);
    if (r->primaries != 1 && r->primaries != 9 && r->primaries != 12)
        return 1;
    if (r->matrix != 0 && r->matrix != 1 && r->matrix != 6 && r->matrix != 9)
        return 1;
    if (r->transfer == 13 && r->primaries == 1)
        r->colour = AR_SRGB;
    if (r->transfer == 13 && r->primaries == 12)
        r->colour = AR_DISPLAY_P3;
    if (r->depth == 10 && r->transfer == 16)
        r->colour = AR_PQ;
    if (r->depth == 10 && r->transfer == 18)
        r->colour = AR_HLG;
    return 1;
}
static int parse(Parser *p, struct ar_heif *r) {
    Span s = p->file, meta = {0};
    Box b;
    CHECK(box(p, &s, &b) && IS(b.type, "ftyp"));
    Span f = b.data;
    CHECK(f.n >= 12 && f.n <= 256 && !(f.n % 4));
    unsigned heic = 0, mif = 0;
    for (unsigned i = 0; f.n; i++) {
        Span t = {f.p, 4};
        u(&f, 4);
        if (!i)
            CHECK(IS(t, "heic") || IS(t, "heix") || IS(t, "mif1"));
        if (i == 1)
            continue;
        if (IS(t, "heic") || IS(t, "heix"))
            heic = 1;
        if (IS(t, "mif1"))
            mif = 1;
        if (IS(t, "tmap"))
            p->tmapBrand = 1;
    }
    CHECK(heic && mif);
    while (s.n) {
        CHECK(box(p, &s, &b));
        if (IS(b.type, "meta"))
            ONCE(meta, b.data);
        else if (IS(b.type, "mdat"))
            ONCE(p->media, b.data);
        else
            CHECK(IS(b.type, "free") || IS(b.type, "skip") || IS(b.type, "sefd"));
    }
    CHECK(p->media.n && !u(&meta, 4) && meta.n <= 4 * 1024 * 1024);
    Span handler = {0}, pitm = {0}, iinf = {0}, iloc = {0}, iprp = {0}, iref = {0}, grpl = {0},
         dinf = {0};
    while (meta.n) {
        CHECK(box(p, &meta, &b));
        if (IS(b.type, "hdlr"))
            ONCE(handler, b.data);
        else if (IS(b.type, "pitm"))
            ONCE(pitm, b.data);
        else if (IS(b.type, "iinf"))
            ONCE(iinf, b.data);
        else if (IS(b.type, "iloc"))
            ONCE(iloc, b.data);
        else if (IS(b.type, "iprp"))
            ONCE(iprp, b.data);
        else if (IS(b.type, "iref"))
            ONCE(iref, b.data);
        else if (IS(b.type, "grpl"))
            ONCE(grpl, b.data);
        else if (IS(b.type, "idat"))
            ONCE(p->idat, b.data);
        else if (IS(b.type, "dinf"))
            ONCE(dinf, b.data);
        else
            CHECK(IS(b.type, "free"));
    }
    if (dinf.p) {
        CHECK(box(p, &dinf, &b) && IS(b.type, "dref") && done(dinf));
        Span ref = b.data;
        CHECK(!u(&ref, 4) && u(&ref, 4) == 1 && box(p, &ref, &b) && done(ref));
        CHECK(IS(b.type, "url ") && u(&b.data, 4) == 1 && done(b.data));
    }
    CHECK(handler.n >= 24 && !readn(&handler, 8) && !memcmp(handler.p, "pict", 4));
    unsigned v = u(&pitm, 1);
    CHECK(v <= 1 && !u(&pitm, 3));
    p->primary = u(&pitm, v ? 4 : 2);
    CHECK(p->primary && done(pitm));
    if (grpl.p) {
        CHECK(box(p, &grpl, &b) && IS(b.type, "altr") && done(grpl));
        Span a = b.data;
        CHECK(!u(&a, 4) && u(&a, 4) && u(&a, 4) == 2);
        p->alternative = u(&a, 4);
        CHECK(p->alternative && u(&a, 4) == p->primary && done(a));
    }
    return info(p, iinf) && locations(p, iloc) && references(p, iref) && properties(p, iprp) &&
           classify(p, r);
}

int ar_probe_heif(const uint8_t *bytes, size_t length, struct ar_heif *result) {
    if (!result)
        return 0;
    memset(result, 0, sizeof *result);
    if (!bytes || !length || length > AR_HEIF_MAX_BYTES)
        return 0;
    Parser *p = calloc(1, sizeof *p);
    if (!p)
        return 0;
    p->file = (Span){bytes, length};
    int ok = parse(p, result);
    free(p);
    if (!ok)
        memset(result, 0, sizeof *result);
    return ok;
}

int ar_heif_sdr_candidate(const struct ar_heif *r) {
    if (!r || !r->primary_id || r->alpha || r->gain != AR_NO_RECOGNIZED_MAP) return 0;
    return r->colour == AR_SRGB || r->colour == AR_DISPLAY_P3 ||
           (r->colour == AR_UNKNOWN && r->icc && r->icc_bytes >= 132);
}
