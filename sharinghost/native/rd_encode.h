#pragma once

#include "base.h"

#define RD_ENCODING_RAW 0
#define RD_ENCODING_COPYRECT 1
#define RD_ENCODING_ZRLE 16

typedef struct _RdEncoder RdEncoder;

RdEncoder *rd_encoder_new (void);
void rd_encoder_free (RdEncoder *encoder);
void rd_encoder_set_format (RdEncoder *encoder, int bits_per_pixel, int depth, bool big_endian,
                            uint16_t red_max, uint16_t green_max, uint16_t blue_max, uint8_t red_shift,
                            uint8_t green_shift, uint8_t blue_shift);
void rd_encoder_set_encodings (RdEncoder *encoder, int preferred, bool copy_rect);
void rd_encoder_invalidate (RdEncoder *encoder);
RdBytes *rd_encoder_encode (RdEncoder *encoder, const uint8_t *framebuffer, int width, int height, int stride,
                           const int *rects, int n_rects);
unsigned rd_encoder_get_copy_count (RdEncoder *encoder);

void rd_convert_pixels (const uint8_t *src, int src_stride, int x, int y, int width, int height, uint8_t *dst,
                        int bits_per_pixel, bool big_endian, uint16_t red_max, uint16_t green_max,
                        uint16_t blue_max, uint8_t red_shift, uint8_t green_shift, uint8_t blue_shift);

size_t rd_bytes_size (RdBytes *bytes);
const uint8_t *rd_bytes_data (RdBytes *bytes);
void rd_bytes_free (RdBytes *bytes);

RdBytes *rd_zlib_pack (const uint8_t *data, size_t size);
RdBytes *rd_zlib_unpack (const uint8_t *data, size_t size, size_t limit, int *problem);
