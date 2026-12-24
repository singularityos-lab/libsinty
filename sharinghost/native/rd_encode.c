#define _GNU_SOURCE
#include "rd_encode.h"

#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define RD_TILE 64
#define RD_SCROLL_MIN_ROWS 32
#define RD_SCROLL_MIN_VOTES 8
#define RD_PALETTE_SLOTS 256

typedef struct {
    int c0;
    int c1;
    int r0;
    int r1;
} RdSpan;

struct _RdEncoder {
    int bits_per_pixel;
    int depth;
    bool big_endian;
    uint16_t red_max;
    uint16_t green_max;
    uint16_t blue_max;
    uint8_t red_shift;
    uint8_t green_shift;
    uint8_t blue_shift;
    int cpixel;
    int cpixel_shift;
    int preferred;
    bool copy_rect;
    z_stream zs;
    bool zs_ready;
    uint8_t *shadow;
    int shadow_width;
    int shadow_height;
    bool shadow_valid;
    RdBytes *stream;
    uint32_t pixels[RD_TILE * RD_TILE];
    uint8_t index[RD_TILE * RD_TILE];
    unsigned copies;
};

static inline uint32_t
scale_channel (uint32_t value, uint16_t max)
{
    return max == 255 ? value : (value * max + 127) / 255;
}

void
rd_convert_pixels (const uint8_t *src, int src_stride, int x, int y, int width, int height, uint8_t *dst,
                   int bits_per_pixel, bool big_endian, uint16_t red_max, uint16_t green_max, uint16_t blue_max,
                   uint8_t red_shift, uint8_t green_shift, uint8_t blue_shift)
{
    int bytes = bits_per_pixel / 8;
    bool native = bits_per_pixel == 32 && !big_endian && red_max == 255 && green_max == 255 && blue_max == 255 &&
                      red_shift == 16 && green_shift == 8 && blue_shift == 0;

    for (int row = 0; row < height; row++) {
        const uint8_t *line = src + (size_t) (y + row) * src_stride + (size_t) x * 4;
        uint8_t *out = dst + (size_t) row * width * bytes;
        if (native) {
            memcpy (out, line, (size_t) width * 4);
            continue;
        }
        for (int col = 0; col < width; col++) {
            const uint8_t *p = line + col * 4;
            uint32_t value = (scale_channel (p[2], red_max) << red_shift) |
                            (scale_channel (p[1], green_max) << green_shift) |
                            (scale_channel (p[0], blue_max) << blue_shift);
            for (int b = 0; b < bytes; b++) {
                int shift = big_endian ? (bytes - 1 - b) * 8 : b * 8;
                out[col * bytes + b] = (uint8_t) (value >> shift);
            }
        }
    }
}

static void
update_cpixel (RdEncoder *e)
{
    uint32_t mask = ((uint32_t) e->red_max << e->red_shift) | ((uint32_t) e->green_max << e->green_shift) |
                   ((uint32_t) e->blue_max << e->blue_shift);
    e->cpixel = e->bits_per_pixel / 8;
    e->cpixel_shift = 0;
    if (e->bits_per_pixel == 32 && e->depth <= 24) {
        if ((mask & 0xff000000u) == 0) {
            e->cpixel = 3;
        } else if ((mask & 0xffu) == 0) {
            e->cpixel = 3;
            e->cpixel_shift = 8;
        }
    }
}

RdEncoder *
rd_encoder_new (void)
{
    RdEncoder *e = rd_new (RdEncoder, 1);
    e->stream = rd_new (RdBytes, 1);
    e->preferred = RD_ENCODING_RAW;
    rd_encoder_set_format (e, 32, 24, false, 255, 255, 255, 16, 8, 0);
    return e;
}

void
rd_encoder_free (RdEncoder *e)
{
    if (e == NULL)
        return;
    if (e->zs_ready)
        deflateEnd (&e->zs);
    rd_bytes_free (e->stream);
    free (e->shadow);
    free (e);
}

void
rd_encoder_set_format (RdEncoder *e, int bits_per_pixel, int depth, bool big_endian, uint16_t red_max,
                       uint16_t green_max, uint16_t blue_max, uint8_t red_shift, uint8_t green_shift, uint8_t blue_shift)
{
    e->bits_per_pixel = bits_per_pixel;
    e->depth = depth;
    e->big_endian = big_endian;
    e->red_max = red_max;
    e->green_max = green_max;
    e->blue_max = blue_max;
    e->red_shift = red_shift;
    e->green_shift = green_shift;
    e->blue_shift = blue_shift;
    update_cpixel (e);
    e->shadow_valid = false;
}

void
rd_encoder_set_encodings (RdEncoder *e, int preferred, bool copy_rect)
{
    e->preferred = preferred == RD_ENCODING_ZRLE ? RD_ENCODING_ZRLE : RD_ENCODING_RAW;
    e->copy_rect = copy_rect;
}

void
rd_encoder_invalidate (RdEncoder *e)
{
    e->shadow_valid = false;
}

unsigned
rd_encoder_get_copy_count (RdEncoder *e)
{
    return e->copies;
}

static void
put16 (RdBytes *b, uint16_t v)
{
    uint8_t d[2] = { (uint8_t) (v >> 8), (uint8_t) v };
    rd_bytes_add (b, d, 2);
}

static void
put32 (RdBytes *b, uint32_t v)
{
    uint8_t d[4] = { (uint8_t) (v >> 24), (uint8_t) (v >> 16), (uint8_t) (v >> 8), (uint8_t) v };
    rd_bytes_add (b, d, 4);
}

static void
rect_header (RdBytes *b, int x, int y, int w, int h, int32_t encoding)
{
    put16 (b, (uint16_t) x);
    put16 (b, (uint16_t) y);
    put16 (b, (uint16_t) w);
    put16 (b, (uint16_t) h);
    put32 (b, (uint32_t) encoding);
}

static inline uint32_t
pixel_value (RdEncoder *e, const uint8_t *p)
{
    return (scale_channel (p[2], e->red_max) << e->red_shift) | (scale_channel (p[1], e->green_max) << e->green_shift) |
           (scale_channel (p[0], e->blue_max) << e->blue_shift);
}

static inline void
put_cpixel (RdEncoder *e, RdBytes *b, uint32_t v)
{
    uint8_t d[4];
    int n = e->cpixel;
    if (n == 3) {
        v >>= e->cpixel_shift;
        if (e->big_endian) {
            d[0] = (uint8_t) (v >> 16);
            d[1] = (uint8_t) (v >> 8);
            d[2] = (uint8_t) v;
        } else {
            d[0] = (uint8_t) v;
            d[1] = (uint8_t) (v >> 8);
            d[2] = (uint8_t) (v >> 16);
        }
    } else {
        for (int i = 0; i < n; i++)
            d[i] = (uint8_t) (v >> (e->big_endian ? (n - 1 - i) * 8 : i * 8));
    }
    rd_bytes_add (b, d, (unsigned) n);
}

static inline size_t
run_bytes (int run)
{
    return (size_t) ((run - 1) / 255 + 1);
}

static inline void
put_run (RdBytes *b, int run)
{
    int r = run - 1;
    uint8_t full = 255;
    while (r >= 255) {
        rd_bytes_add (b, &full, 1);
        r -= 255;
    }
    uint8_t last = (uint8_t) r;
    rd_bytes_add (b, &last, 1);
}

static void
zrle_tile (RdEncoder *e, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    RdBytes *b = e->stream;
    int n = w * h;
    uint32_t keys[RD_PALETTE_SLOTS];
    int16_t slots[RD_PALETTE_SLOTS];
    uint32_t palette[128];
    int colors = 0;
    bool many = false;
    int cp = e->cpixel;

    memset (slots, 0xff, sizeof (slots));
    for (int row = 0; row < h; row++) {
        const uint8_t *line = fb + (size_t) (y + row) * stride + (size_t) x * 4;
        for (int col = 0; col < w; col++) {
            uint32_t v = pixel_value (e, line + col * 4);
            int i = row * w + col;
            e->pixels[i] = v;
            if (many)
                continue;
            unsigned slot = (v * 2654435761u) >> 24;
            while (slots[slot] >= 0 && keys[slot] != v)
                slot = (slot + 1) & (RD_PALETTE_SLOTS - 1);
            if (slots[slot] < 0) {
                if (colors == 127) {
                    many = true;
                    continue;
                }
                keys[slot] = v;
                slots[slot] = (int16_t) colors;
                palette[colors++] = v;
            }
            e->index[i] = (uint8_t) slots[slot];
        }
    }

    if (!many && colors == 1) {
        uint8_t sub = 1;
        rd_bytes_add (b, &sub, 1);
        put_cpixel (e, b, palette[0]);
        return;
    }

    size_t plain = 0;
    size_t pal_rle = 0;
    for (int i = 0; i < n;) {
        int j = i + 1;
        while (j < n && e->pixels[j] == e->pixels[i])
            j++;
        int run = j - i;
        plain += (size_t) cp + run_bytes (run);
        pal_rle += run == 1 ? 1 : 1 + run_bytes (run);
        i = j;
    }

    size_t raw = (size_t) n * cp;
    size_t best = raw;
    int mode = 0;
    if (plain < best) {
        best = plain;
        mode = 128;
    }
    if (!many) {
        size_t palette_rle = (size_t) colors * cp + pal_rle;
        if (palette_rle < best) {
            best = palette_rle;
            mode = 128 + colors;
        }
        if (colors <= 16) {
            int bits = colors == 2 ? 1 : (colors <= 4 ? 2 : 4);
            size_t packed = (size_t) colors * cp + (size_t) h * ((w * bits + 7) / 8);
            if (packed < best) {
                best = packed;
                mode = colors;
            }
        }
    }

    uint8_t sub = (uint8_t) mode;
    rd_bytes_add (b, &sub, 1);
    if (mode == 0) {
        for (int i = 0; i < n; i++)
            put_cpixel (e, b, e->pixels[i]);
    } else if (mode == 128) {
        for (int i = 0; i < n;) {
            int j = i + 1;
            while (j < n && e->pixels[j] == e->pixels[i])
                j++;
            put_cpixel (e, b, e->pixels[i]);
            put_run (b, j - i);
            i = j;
        }
    } else if (mode > 128) {
        for (int c = 0; c < colors; c++)
            put_cpixel (e, b, palette[c]);
        for (int i = 0; i < n;) {
            int j = i + 1;
            while (j < n && e->pixels[j] == e->pixels[i])
                j++;
            uint8_t idx = e->index[i];
            if (j - i == 1) {
                rd_bytes_add (b, &idx, 1);
            } else {
                idx |= 128;
                rd_bytes_add (b, &idx, 1);
                put_run (b, j - i);
            }
            i = j;
        }
    } else {
        for (int c = 0; c < colors; c++)
            put_cpixel (e, b, palette[c]);
        int bits = colors == 2 ? 1 : (colors <= 4 ? 2 : 4);
        for (int row = 0; row < h; row++) {
            uint8_t acc = 0;
            int used = 0;
            for (int col = 0; col < w; col++) {
                acc |= (uint8_t) (e->index[row * w + col] << (8 - bits - used));
                used += bits;
                if (used == 8) {
                    rd_bytes_add (b, &acc, 1);
                    acc = 0;
                    used = 0;
                }
            }
            if (used > 0)
                rd_bytes_add (b, &acc, 1);
        }
    }
}

static bool
ensure_zlib (RdEncoder *e)
{
    if (e->zs_ready)
        return true;
    memset (&e->zs, 0, sizeof (e->zs));
    if (deflateInit (&e->zs, 6) != Z_OK)
        return false;
    e->zs_ready = true;
    return true;
}

static bool
encode_zrle (RdEncoder *e, RdBytes *msg, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    if (!ensure_zlib (e))
        return false;
    rd_bytes_resize (e->stream, 0);
    for (int ty = y; ty < y + h; ty += RD_TILE) {
        int th = RD_MIN (RD_TILE, y + h - ty);
        for (int tx = x; tx < x + w; tx += RD_TILE)
            zrle_tile (e, fb, stride, tx, ty, RD_MIN (RD_TILE, x + w - tx), th);
    }

    unsigned mark = msg->len;
    rect_header (msg, x, y, w, h, RD_ENCODING_ZRLE);
    unsigned length_at = msg->len;
    put32 (msg, 0);
    unsigned start = msg->len;
    e->zs.next_in = e->stream->data;
    e->zs.avail_in = e->stream->len;
    do {
        size_t room = RD_MAX ((size_t) e->zs.avail_in / 2 + 1024, 16384);
        unsigned used = msg->len;
        rd_bytes_resize (msg, used + (unsigned) room);
        e->zs.next_out = msg->data + used;
        e->zs.avail_out = (uInt) room;
        if (deflate (&e->zs, Z_SYNC_FLUSH) == Z_STREAM_ERROR) {
            rd_bytes_resize (msg, mark);
            return false;
        }
        rd_bytes_resize (msg, used + (size_t) (room - e->zs.avail_out));
    } while (e->zs.avail_out == 0 || e->zs.avail_in > 0);
    uint32_t length = msg->len - start;
    msg->data[length_at] = (uint8_t) (length >> 24);
    msg->data[length_at + 1] = (uint8_t) (length >> 16);
    msg->data[length_at + 2] = (uint8_t) (length >> 8);
    msg->data[length_at + 3] = (uint8_t) length;
    return true;
}

static void
encode_raw (RdEncoder *e, RdBytes *msg, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    rect_header (msg, x, y, w, h, RD_ENCODING_RAW);
    int bytes = e->bits_per_pixel / 8;
    unsigned used = msg->len;
    rd_bytes_resize (msg, used + (size_t) ((size_t) w * h * bytes));
    rd_convert_pixels (fb, stride, x, y, w, h, msg->data + used, e->bits_per_pixel, e->big_endian, e->red_max,
                       e->green_max, e->blue_max, e->red_shift, e->green_shift, e->blue_shift);
}

static void
store_shadow (RdEncoder *e, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    for (int row = y; row < y + h; row++)
        memcpy (e->shadow + ((size_t) row * e->shadow_width + x) * 4, fb + (size_t) row * stride + (size_t) x * 4,
                (size_t) w * 4);
}

static bool
tile_changed (RdEncoder *e, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    for (int row = y; row < y + h; row++) {
        if (memcmp (e->shadow + ((size_t) row * e->shadow_width + x) * 4, fb + (size_t) row * stride + (size_t) x * 4,
                    (size_t) w * 4) != 0)
            return true;
    }
    return false;
}

static uint64_t
row_hash (const uint8_t *p, size_t len)
{
    uint64_t h = 1469598103934665603ull;
    const uint32_t *w = (const uint32_t *) p;
    for (size_t i = 0; i < len / 4; i++) {
        h ^= w[i];
        h *= 1099511628211ull;
    }
    return h;
}

static int
scroll_strip (RdEncoder *e, const uint8_t *fb, int stride, int x, int y, int w, int h, int *band_start,
              int *band_length)
{
    if (h < RD_SCROLL_MIN_ROWS * 2)
        return 0;
    size_t bytes = (size_t) w * 4;
    uint64_t *fresh = rd_new (uint64_t, h);
    uint64_t *old = rd_new (uint64_t, h);
    for (int i = 0; i < h; i++) {
        fresh[i] = row_hash (fb + (size_t) (y + i) * stride + (size_t) x * 4, bytes);
        old[i] = row_hash (e->shadow + ((size_t) (y + i) * e->shadow_width + x) * 4, bytes);
    }

    int size = 1;
    while (size < h * 2)
        size <<= 1;
    uint64_t *keys = rd_new (uint64_t, size);
    int *rows = rd_new (int, size);
    for (int i = 0; i < size; i++)
        rows[i] = -2;
    for (int i = 0; i < h; i++) {
        unsigned slot = (size_t) (old[i] * 11400714819323198485ull >> 40) & (size_t) (size - 1);
        while (rows[slot] != -2 && keys[slot] != old[i])
            slot = (slot + 1) & (size_t) (size - 1);
        if (rows[slot] == -2) {
            keys[slot] = old[i];
            rows[slot] = i;
        } else {
            rows[slot] = -1;
        }
    }

    int *votes = rd_new (int, h * 2);
    for (int i = 0; i < h; i++) {
        if (i > 0 && fresh[i] == fresh[i - 1])
            continue;
        unsigned slot = (size_t) (fresh[i] * 11400714819323198485ull >> 40) & (size_t) (size - 1);
        while (rows[slot] != -2 && keys[slot] != fresh[i])
            slot = (slot + 1) & (size_t) (size - 1);
        if (rows[slot] < 0 || rows[slot] == i)
            continue;
        votes[rows[slot] - i + h]++;
    }
    int best = 0;
    int best_votes = 0;
    for (int d = 0; d < h * 2; d++) {
        if (votes[d] > best_votes) {
            best_votes = votes[d];
            best = d - h;
        }
    }
    free (votes);
    free (keys);
    free (rows);

    int result = 0;
    if (best != 0 && best_votes >= RD_SCROLL_MIN_VOTES) {
        int run_start = -1;
        int top_start = 0;
        int top_length = 0;
        for (int i = 0; i <= h; i++) {
            bool match = i < h && i + best >= 0 && i + best < h && fresh[i] == old[i + best] &&
                             memcmp (fb + (size_t) (y + i) * stride + (size_t) x * 4,
                                     e->shadow + ((size_t) (y + i + best) * e->shadow_width + x) * 4, bytes) == 0;
            if (match && run_start < 0)
                run_start = i;
            if (!match && run_start >= 0) {
                if (i - run_start > top_length) {
                    top_length = i - run_start;
                    top_start = run_start;
                }
                run_start = -1;
            }
        }
        int unchanged = 0;
        for (int i = top_start; i < top_start + top_length; i++) {
            if (fresh[i] == old[i])
                unchanged++;
        }
        if (top_length >= RD_SCROLL_MIN_ROWS && unchanged < top_length) {
            *band_start = top_start;
            *band_length = top_length;
            result = best;
        }
    }
    free (fresh);
    free (old);
    return result;
}

static void
apply_copy (RdEncoder *e, int x, int y, int w, int h, int src_y)
{
    size_t bytes = (size_t) w * 4;
    if (src_y > y) {
        for (int row = 0; row < h; row++)
            memmove (e->shadow + ((size_t) (y + row) * e->shadow_width + x) * 4,
                     e->shadow + ((size_t) (src_y + row) * e->shadow_width + x) * 4, bytes);
    } else {
        for (int row = h - 1; row >= 0; row--)
            memmove (e->shadow + ((size_t) (y + row) * e->shadow_width + x) * 4,
                     e->shadow + ((size_t) (src_y + row) * e->shadow_width + x) * 4, bytes);
    }
}

static void
flush_copy (RdEncoder *e, RdBytes *msg, int x0, int x1, int y, int length, int src_y)
{
    rect_header (msg, x0, y, x1 - x0, length, RD_ENCODING_COPYRECT);
    put16 (msg, (uint16_t) x0);
    put16 (msg, (uint16_t) src_y);
    apply_copy (e, x0, y, x1 - x0, length, src_y);
}

static int
copy_rects (RdEncoder *e, RdBytes *msg, const uint8_t *fb, int stride, int x, int y, int w, int h)
{
    int count = 0;
    int cur_dy = 0;
    int cur_start = 0;
    int cur_length = 0;
    int cur_x0 = 0;
    int cur_x1 = 0;

    for (int sx = x; sx < x + w; sx += RD_TILE) {
        int sw = RD_MIN (RD_TILE, x + w - sx);
        int start = 0;
        int length = 0;
        int dy = scroll_strip (e, fb, stride, sx, y, sw, h, &start, &length);
        if (dy != 0 && cur_dy == dy && start == cur_start && length == cur_length) {
            cur_x1 = sx + sw;
            continue;
        }
        if (cur_dy != 0) {
            flush_copy (e, msg, cur_x0, cur_x1, y + cur_start, cur_length, y + cur_start + cur_dy);
            count++;
        }
        cur_dy = dy;
        cur_start = start;
        cur_length = length;
        cur_x0 = sx;
        cur_x1 = sx + sw;
    }
    if (cur_dy != 0) {
        flush_copy (e, msg, cur_x0, cur_x1, y + cur_start, cur_length, y + cur_start + cur_dy);
        count++;
    }
    return count;
}

static void
changed_spans (RdEncoder *e, const uint8_t *fb, int stride, int x, int y, int w, int h, RdInts *out)
{
    int cols = (w + RD_TILE - 1) / RD_TILE;
    int rows = (h + RD_TILE - 1) / RD_TILE;
    RdSpan *spans = NULL;
    unsigned n_spans = 0;

    for (int r = 0; r < rows; r++) {
        int ty = y + r * RD_TILE;
        int th = RD_MIN (RD_TILE, y + h - ty);
        int c = 0;
        while (c < cols) {
            int tx = x + c * RD_TILE;
            if (!tile_changed (e, fb, stride, tx, ty, RD_MIN (RD_TILE, x + w - tx), th)) {
                c++;
                continue;
            }
            int c0 = c;
            while (c < cols) {
                int cx = x + c * RD_TILE;
                if (!tile_changed (e, fb, stride, cx, ty, RD_MIN (RD_TILE, x + w - cx), th))
                    break;
                c++;
            }
            bool merged = false;
            for (unsigned i = 0; i < n_spans; i++) {
                RdSpan *s = &spans[i];
                if (s->c0 == c0 && s->c1 == c && s->r1 == r) {
                    s->r1 = r + 1;
                    merged = true;
                    break;
                }
            }
            if (!merged) {
                RdSpan s = { c0, c, r, r + 1 };
                spans = realloc (spans, (n_spans + 1) * sizeof (RdSpan));
                if (spans == NULL)
                    abort ();
                spans[n_spans++] = s;
            }
        }
    }
    for (unsigned i = 0; i < n_spans; i++) {
        RdSpan *s = &spans[i];
        int rx = x + s->c0 * RD_TILE;
        int ry = y + s->r0 * RD_TILE;
        int rect[4] = { rx, ry, RD_MIN (x + s->c1 * RD_TILE, x + w) - rx, RD_MIN (y + s->r1 * RD_TILE, y + h) - ry };
        rd_ints_add (out, rect, 4);
    }
    free (spans);
}

RdBytes *
rd_encoder_encode (RdEncoder *e, const uint8_t *fb, int width, int height, int stride, const int *rects,
                   int n_rects)
{
    if (e->shadow_width != width || e->shadow_height != height || e->shadow == NULL) {
        free (e->shadow);
        e->shadow = rd_alloc ((size_t) width * height * 4);
        e->shadow_width = width;
        e->shadow_height = height;
        e->shadow_valid = false;
    }

    RdBytes *msg = rd_new (RdBytes, 1);
    uint8_t head[4] = { 0, 0, 0, 0 };
    rd_bytes_add (msg, head, 4);
    int count = 0;
    uint64_t area = 0;
    RdInts work = { 0 };

    for (int i = 0; i + 3 < n_rects; i += 4) {
        int x = RD_CLAMP (rects[i], 0, width);
        int y = RD_CLAMP (rects[i + 1], 0, height);
        int w = RD_MIN (rects[i + 2], width - x);
        int h = RD_MIN (rects[i + 3], height - y);
        if (w <= 0 || h <= 0)
            continue;
        area += (uint64_t) w * h;
        if (e->shadow_valid && e->copy_rect) {
            int copies = copy_rects (e, msg, fb, stride, x, y, w, h);
            count += copies;
            e->copies += (unsigned) copies;
        }
        if (e->shadow_valid) {
            changed_spans (e, fb, stride, x, y, w, h, &work);
        } else {
            int rect[4] = { x, y, w, h };
            rd_ints_add (&work, rect, 4);
        }
    }

    bool was_valid = e->shadow_valid;
    for (unsigned i = 0; i + 3 < work.len; i += 4) {
        int *r = &work.data[i];
        if (e->preferred != RD_ENCODING_ZRLE || !encode_zrle (e, msg, fb, stride, r[0], r[1], r[2], r[3]))
            encode_raw (e, msg, fb, stride, r[0], r[1], r[2], r[3]);
        store_shadow (e, fb, stride, r[0], r[1], r[2], r[3]);
        count++;
    }
    rd_ints_clear (&work);
    if (!was_valid && area >= (uint64_t) width * height)
        e->shadow_valid = true;

    if (count == 0 || count > 0xffff) {
        rd_bytes_free (msg);
        if (count > 0xffff)
            e->shadow_valid = false;
        return NULL;
    }
    msg->data[2] = (uint8_t) (count >> 8);
    msg->data[3] = (uint8_t) count;
    return msg;
}

size_t
rd_bytes_size (RdBytes *bytes)
{
    return bytes->len;
}

const uint8_t *
rd_bytes_data (RdBytes *bytes)
{
    return bytes->data;
}

void
rd_bytes_free (RdBytes *bytes)
{
    if (bytes == NULL)
        return;
    rd_bytes_clear (bytes);
    free (bytes);
}

RdBytes *
rd_zlib_pack (const uint8_t *data, size_t size)
{
    RdBytes *packed = rd_new (RdBytes, 1);
    uLongf room = compressBound (size);
    rd_bytes_resize (packed, room);
    if (compress2 (packed->data, &room, data, size, Z_DEFAULT_COMPRESSION) != Z_OK) {
        rd_bytes_free (packed);
        return NULL;
    }
    rd_bytes_resize (packed, room);
    return packed;
}

/// Unpacks at most limit bytes; problem is 1 for damaged data and 2 for too much of it.
RdBytes *
rd_zlib_unpack (const uint8_t *data, size_t size, size_t limit, int *problem)
{
    z_stream stream = { 0 };
    uint8_t part[16384];
    int state = Z_OK;
    *problem = 0;
    if (inflateInit (&stream) != Z_OK) {
        *problem = 1;
        return NULL;
    }
    RdBytes *plain = rd_new (RdBytes, 1);
    stream.next_in = (Bytef *) data;
    stream.avail_in = (uInt) size;
    while (state != Z_STREAM_END && *problem == 0) {
        stream.next_out = part;
        stream.avail_out = sizeof (part);
        state = inflate (&stream, Z_NO_FLUSH);
        size_t got = sizeof (part) - stream.avail_out;
        if (state != Z_OK && state != Z_STREAM_END)
            *problem = 1;
        else if (plain->len + got > limit)
            *problem = 2;
        else
            rd_bytes_add (plain, part, got);
    }
    inflateEnd (&stream);
    if (*problem != 0) {
        rd_bytes_free (plain);
        return NULL;
    }
    return plain;
}
