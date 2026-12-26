#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jpeglib.h>
#include <png.h>
#include <webp/encode.h>

typedef struct {
    int32_t width;
    int32_t height;
    int32_t channels;
    uint8_t *pixels;
} codec_raster;

typedef struct {
    uint8_t *data;
    uint64_t size;
    int32_t width;
} codec_blob;

typedef struct {
    struct jpeg_error_mgr base;
    jmp_buf escape;
} codec_jpeg_error;

static void codec_jpeg_fail(j_common_ptr info) {
    codec_jpeg_error *error = (codec_jpeg_error *)info->err;
    longjmp(error->escape, 1);
}

static void codec_jpeg_quiet(j_common_ptr info, int level) {
    (void)info;
    (void)level;
}

static codec_raster *codec_raster_new(int32_t width, int32_t height,
                                      int32_t channels) {
    if (width <= 0 || height <= 0 || channels <= 0) {
        return NULL;
    }
    uint64_t size = (uint64_t)width * (uint64_t)height * (uint64_t)channels;
    if (size > (uint64_t)1 << 32) {
        return NULL;
    }
    codec_raster *raster = calloc(1, sizeof(codec_raster));
    if (raster == NULL) {
        return NULL;
    }
    raster->pixels = malloc(size);
    if (raster->pixels == NULL) {
        free(raster);
        return NULL;
    }
    raster->width = width;
    raster->height = height;
    raster->channels = channels;
    return raster;
}

static void codec_raster_free(codec_raster *raster) {
    if (raster == NULL) {
        return;
    }
    free(raster->pixels);
    free(raster);
}

static uint32_t codec_read16(const uint8_t *at, int little) {
    if (little) {
        return (uint32_t)at[0] | ((uint32_t)at[1] << 8);
    }
    return ((uint32_t)at[0] << 8) | (uint32_t)at[1];
}

static uint32_t codec_read32(const uint8_t *at, int little) {
    if (little) {
        return (uint32_t)at[0] | ((uint32_t)at[1] << 8) |
               ((uint32_t)at[2] << 16) | ((uint32_t)at[3] << 24);
    }
    return ((uint32_t)at[0] << 24) | ((uint32_t)at[1] << 16) |
           ((uint32_t)at[2] << 8) | (uint32_t)at[3];
}

static int32_t codec_exif_orientation(const uint8_t *data, uint64_t size) {
    uint64_t at = 2;
    while (at + 4 <= size && data[at] == 0xff) {
        uint8_t marker = data[at + 1];
        uint32_t length = codec_read16(data + at + 2, 0);
        if (marker == 0xda || length < 2 || at + 2 + length > size) {
            return 1;
        }
        const uint8_t *segment = data + at + 4;
        uint32_t body = length - 2;
        if (marker == 0xe1 && body >= 14 && memcmp(segment, "Exif\0\0", 6) == 0) {
            const uint8_t *tiff = segment + 6;
            uint32_t tiff_size = body - 6;
            int little = tiff[0] == 'I';
            uint32_t first = codec_read32(tiff + 4, little);
            if (first + 2 > tiff_size) {
                return 1;
            }
            uint32_t count = codec_read16(tiff + first, little);
            for (uint32_t index = 0; index < count; index++) {
                uint32_t entry = first + 2 + index * 12;
                if (entry + 12 > tiff_size) {
                    return 1;
                }
                if (codec_read16(tiff + entry, little) == 0x0112) {
                    uint32_t value = codec_read16(tiff + entry + 8, little);
                    if (value >= 1 && value <= 8) {
                        return (int32_t)value;
                    }
                    return 1;
                }
            }
            return 1;
        }
        at += 2 + length;
    }
    return 1;
}

static codec_raster *codec_oriented(codec_raster *source, int32_t orientation) {
    if (orientation <= 1 || orientation > 8) {
        return source;
    }
    int turned = orientation >= 5;
    int32_t width = turned ? source->height : source->width;
    int32_t height = turned ? source->width : source->height;
    int32_t channels = source->channels;
    codec_raster *out = codec_raster_new(width, height, channels);
    if (out == NULL) {
        return source;
    }
    for (int32_t y = 0; y < source->height; y++) {
        for (int32_t x = 0; x < source->width; x++) {
            int32_t tx = x;
            int32_t ty = y;
            int32_t w = source->width - 1;
            int32_t h = source->height - 1;
            switch (orientation) {
            case 2:
                tx = w - x;
                break;
            case 3:
                tx = w - x;
                ty = h - y;
                break;
            case 4:
                ty = h - y;
                break;
            case 5:
                tx = y;
                ty = x;
                break;
            case 6:
                tx = h - y;
                ty = x;
                break;
            case 7:
                tx = h - y;
                ty = w - x;
                break;
            case 8:
                tx = y;
                ty = w - x;
                break;
            default:
                break;
            }
            memcpy(out->pixels + ((uint64_t)ty * width + tx) * channels,
                   source->pixels +
                       ((uint64_t)y * source->width + x) * channels,
                   (size_t)channels);
        }
    }
    codec_raster_free(source);
    return out;
}

static codec_raster *codec_decode_jpeg(const uint8_t *data, uint64_t size) {
    struct jpeg_decompress_struct info;
    codec_jpeg_error error;
    codec_raster *volatile raster = NULL;
    info.err = jpeg_std_error(&error.base);
    error.base.error_exit = codec_jpeg_fail;
    error.base.emit_message = codec_jpeg_quiet;
    if (setjmp(error.escape)) {
        jpeg_destroy_decompress(&info);
        codec_raster_free(raster);
        return NULL;
    }
    jpeg_create_decompress(&info);
    jpeg_mem_src(&info, data, (unsigned long)size);
    jpeg_read_header(&info, TRUE);
    int cmyk = info.jpeg_color_space == JCS_CMYK ||
               info.jpeg_color_space == JCS_YCCK;
    int adobe = info.saw_Adobe_marker;
    info.out_color_space = cmyk ? JCS_CMYK : JCS_RGB;
    jpeg_start_decompress(&info);
    raster = codec_raster_new((int32_t)info.output_width,
                              (int32_t)info.output_height, 3);
    if (raster == NULL) {
        jpeg_destroy_decompress(&info);
        return NULL;
    }
    uint8_t *row = malloc((size_t)info.output_width * info.output_components);
    if (row == NULL) {
        jpeg_destroy_decompress(&info);
        codec_raster_free(raster);
        return NULL;
    }
    while (info.output_scanline < info.output_height) {
        uint32_t y = info.output_scanline;
        JSAMPROW rows[1] = {row};
        jpeg_read_scanlines(&info, rows, 1);
        uint8_t *target = raster->pixels + (uint64_t)y * info.output_width * 3;
        for (uint32_t x = 0; x < info.output_width; x++) {
            if (!cmyk) {
                memcpy(target + x * 3, row + x * 3, 3);
                continue;
            }
            uint32_t c = row[x * 4];
            uint32_t m = row[x * 4 + 1];
            uint32_t yy = row[x * 4 + 2];
            uint32_t k = row[x * 4 + 3];
            if (!adobe) {
                c = 255 - c;
                m = 255 - m;
                yy = 255 - yy;
                k = 255 - k;
            }
            target[x * 3] = (uint8_t)(c * k / 255);
            target[x * 3 + 1] = (uint8_t)(m * k / 255);
            target[x * 3 + 2] = (uint8_t)(yy * k / 255);
        }
    }
    free(row);
    jpeg_finish_decompress(&info);
    jpeg_destroy_decompress(&info);
    return codec_oriented(raster, codec_exif_orientation(data, size));
}

static codec_raster *codec_decode_png(const uint8_t *data, uint64_t size) {
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_memory(&image, data, (size_t)size)) {
        return NULL;
    }
    int alpha = (image.format & PNG_FORMAT_FLAG_ALPHA) != 0;
    image.format = alpha ? PNG_FORMAT_RGBA : PNG_FORMAT_RGB;
    codec_raster *raster = codec_raster_new((int32_t)image.width,
                                            (int32_t)image.height,
                                            alpha ? 4 : 3);
    if (raster == NULL) {
        png_image_free(&image);
        return NULL;
    }
    if (!png_image_finish_read(&image, NULL, raster->pixels, 0, NULL)) {
        png_image_free(&image);
        codec_raster_free(raster);
        return NULL;
    }
    return raster;
}

uint64_t sinty_codec_decode(const uint8_t *data, uint64_t size) {
    if (data == NULL || size < 8) {
        return 0;
    }
    if (data[0] == 0xff && data[1] == 0xd8) {
        return (uint64_t)(uintptr_t)codec_decode_jpeg(data, size);
    }
    if (memcmp(data, "\x89PNG\r\n\x1a\n", 8) == 0) {
        return (uint64_t)(uintptr_t)codec_decode_png(data, size);
    }
    return 0;
}

uint64_t sinty_codec_raster(int32_t width, int32_t height, int32_t channels,
                            const uint8_t *pixels) {
    codec_raster *raster = codec_raster_new(width, height, channels);
    if (raster == NULL) {
        return 0;
    }
    memcpy(raster->pixels, pixels,
           (size_t)width * (size_t)height * (size_t)channels);
    return (uint64_t)(uintptr_t)raster;
}

static codec_raster *codec_of(uint64_t handle) {
    return (codec_raster *)(uintptr_t)handle;
}

int32_t sinty_codec_width(uint64_t handle) { return codec_of(handle)->width; }

int32_t sinty_codec_height(uint64_t handle) {
    return codec_of(handle)->height;
}

int32_t sinty_codec_channels(uint64_t handle) {
    return codec_of(handle)->channels;
}

const uint8_t *sinty_codec_pixels(uint64_t handle) {
    return codec_of(handle)->pixels;
}

void sinty_codec_free(uint64_t handle) { codec_raster_free(codec_of(handle)); }

uint64_t sinty_codec_orient(uint64_t handle, int32_t orientation) {
    return (uint64_t)(uintptr_t)codec_oriented(codec_of(handle), orientation);
}

uint64_t sinty_codec_scale(uint64_t handle, int32_t width, int32_t height) {
    codec_raster *source = codec_of(handle);
    int32_t channels = source->channels;
    codec_raster *out = codec_raster_new(width, height, channels);
    if (out == NULL) {
        return 0;
    }
    double sx = (double)source->width / width;
    double sy = (double)source->height / height;
    for (int32_t y = 0; y < height; y++) {
        int32_t y0 = (int32_t)(y * sy);
        int32_t y1 = (int32_t)((y + 1) * sy);
        if (y1 <= y0) {
            y1 = y0 + 1;
        }
        if (y1 > source->height) {
            y1 = source->height;
        }
        for (int32_t x = 0; x < width; x++) {
            int32_t x0 = (int32_t)(x * sx);
            int32_t x1 = (int32_t)((x + 1) * sx);
            if (x1 <= x0) {
                x1 = x0 + 1;
            }
            if (x1 > source->width) {
                x1 = source->width;
            }
            uint64_t sums[4] = {0, 0, 0, 0};
            uint64_t count = 0;
            for (int32_t yy = y0; yy < y1; yy++) {
                const uint8_t *line =
                    source->pixels + (uint64_t)yy * source->width * channels;
                for (int32_t xx = x0; xx < x1; xx++) {
                    for (int32_t c = 0; c < channels; c++) {
                        sums[c] += line[xx * channels + c];
                    }
                    count++;
                }
            }
            uint8_t *target =
                out->pixels + ((uint64_t)y * width + x) * channels;
            for (int32_t c = 0; c < channels; c++) {
                target[c] = (uint8_t)((sums[c] + count / 2) / count);
            }
        }
    }
    return (uint64_t)(uintptr_t)out;
}

static uint64_t codec_blob_new(uint8_t *data, uint64_t size) {
    codec_blob *blob = calloc(1, sizeof(codec_blob));
    if (blob == NULL) {
        free(data);
        return 0;
    }
    blob->data = data;
    blob->size = size;
    return (uint64_t)(uintptr_t)blob;
}

uint64_t sinty_codec_encode_jpeg(uint64_t handle, int32_t quality) {
    codec_raster *raster = codec_of(handle);
    if (raster->channels != 4 && raster->channels != 3 &&
        raster->channels != 1) {
        return 0;
    }
    unsigned char *volatile line = NULL;
    if (raster->channels == 4) {
        line = malloc((size_t)raster->width * 3);
        if (line == NULL) {
            return 0;
        }
    }
    struct jpeg_compress_struct info;
    codec_jpeg_error error;
    unsigned char *volatile output = NULL;
    unsigned long size = 0;
    info.err = jpeg_std_error(&error.base);
    error.base.error_exit = codec_jpeg_fail;
    error.base.emit_message = codec_jpeg_quiet;
    if (setjmp(error.escape)) {
        jpeg_destroy_compress(&info);
        free(output);
        free(line);
        return 0;
    }
    jpeg_create_compress(&info);
    unsigned char *target = NULL;
    jpeg_mem_dest(&info, &target, &size);
    info.image_width = (JDIMENSION)raster->width;
    info.image_height = (JDIMENSION)raster->height;
    info.input_components = raster->channels == 1 ? 1 : 3;
    info.in_color_space = raster->channels == 1 ? JCS_GRAYSCALE : JCS_RGB;
    jpeg_set_defaults(&info);
    jpeg_set_quality(&info, quality, TRUE);
    jpeg_start_compress(&info, TRUE);
    while (info.next_scanline < info.image_height) {
        unsigned char *from = raster->pixels + (uint64_t)info.next_scanline *
                                                   raster->width *
                                                   raster->channels;
        if (line != NULL) {
            for (JDIMENSION x = 0; x < info.image_width; x++) {
                memcpy(line + (size_t)x * 3, from + (size_t)x * 4, 3);
            }
            from = line;
        }
        JSAMPROW rows[1] = {from};
        jpeg_write_scanlines(&info, rows, 1);
    }
    jpeg_finish_compress(&info);
    output = target;
    jpeg_destroy_compress(&info);
    free(line);
    uint8_t *copy = malloc(size);
    if (copy == NULL) {
        free(output);
        return 0;
    }
    memcpy(copy, output, size);
    free(output);
    return codec_blob_new(copy, size);
}

uint64_t sinty_codec_encode_png(uint64_t handle) {
    codec_raster *raster = codec_of(handle);
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    image.width = (png_uint_32)raster->width;
    image.height = (png_uint_32)raster->height;
    switch (raster->channels) {
    case 1:
        image.format = PNG_FORMAT_GRAY;
        break;
    case 3:
        image.format = PNG_FORMAT_RGB;
        break;
    case 4:
        image.format = PNG_FORMAT_RGBA;
        break;
    default:
        return 0;
    }
    png_alloc_size_t size = 0;
    if (!png_image_write_to_memory(&image, NULL, &size, 0, raster->pixels, 0,
                                   NULL)) {
        return 0;
    }
    uint8_t *data = malloc(size);
    if (data == NULL) {
        return 0;
    }
    if (!png_image_write_to_memory(&image, data, &size, 0, raster->pixels, 0,
                                   NULL)) {
        free(data);
        return 0;
    }
    return codec_blob_new(data, size);
}

uint64_t sinty_codec_encode_webp(uint64_t handle, double quality) {
    codec_raster *raster = codec_of(handle);
    uint8_t *data = NULL;
    size_t size = 0;
    if (raster->channels == 4) {
        size = WebPEncodeRGBA(raster->pixels, raster->width, raster->height,
                              raster->width * 4, (float)quality, &data);
    } else if (raster->channels == 3) {
        size = WebPEncodeRGB(raster->pixels, raster->width, raster->height,
                             raster->width * 3, (float)quality, &data);
    }
    if (size == 0) {
        WebPFree(data);
        return 0;
    }
    uint8_t *copy = malloc(size);
    if (copy != NULL) {
        memcpy(copy, data, size);
    }
    WebPFree(data);
    return copy == NULL ? 0 : codec_blob_new(copy, size);
}

static void codec_put(uint8_t **at, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++) {
        *(*at)++ = (uint8_t)(value >> (8 * i));
    }
}

static void codec_entry(uint8_t **at, uint32_t tag, uint32_t kind,
                        uint32_t count, uint32_t value) {
    codec_put(at, tag, 2);
    codec_put(at, kind, 2);
    codec_put(at, count, 4);
    codec_put(at, value, 4);
}

/* Writes one uncompressed strip with the alpha kept apart from the colours. */
uint64_t sinty_codec_encode_tiff(uint64_t handle) {
    codec_raster *raster = codec_of(handle);
    uint32_t channels = (uint32_t)raster->channels;
    uint64_t body =
        (uint64_t)raster->width * (uint64_t)raster->height * channels;
    if ((channels != 1 && channels != 3 && channels != 4) ||
        body > UINT32_MAX - 512) {
        return 0;
    }
    uint32_t entries = channels == 4 ? 11 : 10;
    uint32_t depths = 8 + 2 + entries * 12 + 4;
    uint32_t start = depths + 8;
    uint8_t *data = malloc(start + body);
    if (data == NULL) {
        return 0;
    }
    uint8_t *at = data;
    memcpy(at, "II*\0", 4);
    at += 4;
    codec_put(&at, 8, 4);
    codec_put(&at, entries, 2);
    codec_entry(&at, 256, 4, 1, (uint32_t)raster->width);
    codec_entry(&at, 257, 4, 1, (uint32_t)raster->height);
    codec_entry(&at, 258, 3, channels, channels == 1 ? 8 : depths);
    codec_entry(&at, 259, 3, 1, 1);
    codec_entry(&at, 262, 3, 1, channels == 1 ? 1 : 2);
    codec_entry(&at, 273, 4, 1, start);
    codec_entry(&at, 277, 3, 1, channels);
    codec_entry(&at, 278, 4, 1, (uint32_t)raster->height);
    codec_entry(&at, 279, 4, 1, (uint32_t)body);
    codec_entry(&at, 284, 3, 1, 1);
    if (channels == 4) {
        codec_entry(&at, 338, 3, 1, 2);
    }
    codec_put(&at, 0, 4);
    for (int i = 0; i < 4; i++) {
        codec_put(&at, 8, 2);
    }
    memcpy(at, raster->pixels, body);
    return codec_blob_new(data, start + body);
}

const uint8_t *sinty_codec_blob_data(uint64_t handle) {
    return ((codec_blob *)(uintptr_t)handle)->data;
}

uint64_t sinty_codec_blob_size(uint64_t handle) {
    return ((codec_blob *)(uintptr_t)handle)->size;
}

void sinty_codec_blob_free(uint64_t handle) {
    codec_blob *blob = (codec_blob *)(uintptr_t)handle;
    if (blob == NULL) {
        return;
    }
    free(blob->data);
    free(blob);
}

uint8_t *sinty_codec_scratch(uint64_t size) {
    return malloc(size == 0 ? 1 : (size_t)size);
}

void sinty_codec_scratch_free(uint8_t *data) { free(data); }

int32_t sinty_codec_orientation(const uint8_t *data, uint64_t size) {
    if (data == NULL || size < 4 || data[0] != 0xff || data[1] != 0xd8) {
        return 1;
    }
    return codec_exif_orientation(data, size);
}

typedef struct {
    const unsigned char *data;
    size_t size;
    size_t at;
    png_structp png;
    png_infop info;
    unsigned char *pixels;
    unsigned char **rows;
    float *floats;
    int32_t width;
    int32_t height;
} codec_deep;

static void codec_deep_read(png_structp png, png_bytep target, size_t length) {
    codec_deep *deep = png_get_io_ptr(png);
    if (length > deep->size - deep->at) {
        png_error(png, "truncated");
    }
    memcpy(target, deep->data + deep->at, length);
    deep->at += length;
}

static void codec_deep_quiet(png_structp png, png_const_charp message) {
    (void)png;
    (void)message;
}

static PNG_NORETURN void codec_deep_fail(png_structp png,
                                         png_const_charp message) {
    (void)message;
    png_longjmp(png, 1);
}

static void codec_deep_rows(codec_deep *deep) {
    png_structp png = deep->png;
    if (setjmp(png_jmpbuf(png))) {
        free(deep->floats);
        deep->floats = NULL;
        return;
    }
    png_set_read_fn(png, deep, codec_deep_read);
    png_read_info(png, deep->info);
    if (png_get_bit_depth(png, deep->info) != 16) {
        return;
    }
    png_set_gray_to_rgb(png);
    png_set_tRNS_to_alpha(png);
    png_set_add_alpha(png, 0xffff, PNG_FILLER_AFTER);
    png_set_interlace_handling(png);
    png_read_update_info(png, deep->info);
    size_t width = png_get_image_width(png, deep->info);
    size_t height = png_get_image_height(png, deep->info);
    if (width > 65535 || height > 65535 || width * height > 268435456 ||
        png_get_rowbytes(png, deep->info) != width * 8) {
        return;
    }
    deep->pixels = malloc(width * height * 8);
    deep->rows = malloc(height * sizeof *deep->rows);
    deep->floats = malloc(width * height * 4 * sizeof(float));
    if (deep->pixels == NULL || deep->rows == NULL || deep->floats == NULL) {
        png_error(png, "memory");
    }
    for (size_t y = 0; y < height; y++) {
        deep->rows[y] = deep->pixels + y * width * 8;
    }
    png_read_image(png, deep->rows);
    for (size_t i = 0; i < width * height * 4; i++) {
        unsigned sample = (unsigned)deep->pixels[i * 2] << 8 |
                          (unsigned)deep->pixels[i * 2 + 1];
        deep->floats[i] = (float)sample / 65535.0f;
    }
    deep->width = (int32_t)width;
    deep->height = (int32_t)height;
}

/* Reads a PNG of 16 bits a channel as RGBA floats, or returns 0 for any other file. */
uint64_t sinty_codec_decode_deep_png(const uint8_t *data, uint64_t size) {
    if (size < 8 || png_sig_cmp(data, 0, 8) != 0) {
        return 0;
    }
    codec_deep deep = {.data = data, .size = (size_t)size};
    deep.png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL,
                                      codec_deep_quiet);
    if (deep.png == NULL) {
        return 0;
    }
    png_set_error_fn(deep.png, NULL, codec_deep_fail, codec_deep_quiet);
    deep.info = png_create_info_struct(deep.png);
    if (deep.info != NULL) {
        codec_deep_rows(&deep);
    }
    png_destroy_read_struct(&deep.png, &deep.info, NULL);
    free(deep.pixels);
    free(deep.rows);
    if (deep.floats == NULL) {
        return 0;
    }
    uint64_t handle = codec_blob_new((uint8_t *)deep.floats,
                                     (uint64_t)deep.width *
                                         (uint64_t)deep.height * 4 *
                                         sizeof(float));
    if (handle != 0) {
        ((codec_blob *)(uintptr_t)handle)->width = deep.width;
    }
    return handle;
}

int32_t sinty_codec_blob_height(uint64_t handle) {
    codec_blob *blob = (codec_blob *)(uintptr_t)handle;
    return (int32_t)(blob->size / 16 / (uint64_t)blob->width);
}

int32_t sinty_codec_blob_width(uint64_t handle) {
    return ((codec_blob *)(uintptr_t)handle)->width;
}

/* Copies the bytes of a blob to a buffer that holds as many. */
void sinty_codec_blob_copy(uint64_t handle, uint8_t *target) {
    memcpy(target, sinty_codec_blob_data(handle),
           (size_t)sinty_codec_blob_size(handle));
}
