#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void *(*scanner_create_fn)(void);
typedef int (*scanner_config_fn)(void *, int, int, int);
typedef void (*scanner_destroy_fn)(void *);
typedef void *(*image_create_fn)(void);
typedef void (*image_set_format_fn)(void *, unsigned long);
typedef void (*image_set_size_fn)(void *, unsigned, unsigned);
typedef void (*image_set_data_fn)(void *, const void *, unsigned long, void (*)(void *));
typedef int (*scan_image_fn)(void *, void *);
typedef const void *(*first_symbol_fn)(const void *);
typedef const void *(*symbol_next_fn)(const void *);
typedef const char *(*symbol_data_fn)(const void *);
typedef unsigned (*symbol_length_fn)(const void *);
typedef int (*symbol_type_fn)(const void *);
typedef void (*image_destroy_fn)(void *);

static struct {
    int tried;
    void *lib;
    scanner_create_fn scanner_create;
    scanner_config_fn scanner_config;
    scanner_destroy_fn scanner_destroy;
    image_create_fn image_create;
    image_set_format_fn image_set_format;
    image_set_size_fn image_set_size;
    image_set_data_fn image_set_data;
    scan_image_fn scan_image;
    first_symbol_fn first_symbol;
    symbol_next_fn symbol_next;
    symbol_data_fn symbol_data;
    symbol_length_fn symbol_length;
    symbol_type_fn symbol_type;
    image_destroy_fn image_destroy;
} zb;

typedef struct {
    int32_t count;
    int32_t capacity;
    char **items;
} sinty_qr_result;

static int load_zbar(void) {
    if (zb.tried)
        return zb.lib != NULL;
    zb.tried = 1;
    zb.lib = dlopen("libzbar.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (zb.lib == NULL)
        return 0;
#define SYM(field, name) do { \
        void *symbol = dlsym(zb.lib, name); \
        memcpy(&zb.field, &symbol, sizeof(symbol)); \
        if (zb.field == NULL) { dlclose(zb.lib); zb.lib = NULL; return 0; } \
    } while (0);
    SYM(scanner_create, "zbar_image_scanner_create")
    SYM(scanner_config, "zbar_image_scanner_set_config")
    SYM(scanner_destroy, "zbar_image_scanner_destroy")
    SYM(image_create, "zbar_image_create")
    SYM(image_set_format, "zbar_image_set_format")
    SYM(image_set_size, "zbar_image_set_size")
    SYM(image_set_data, "zbar_image_set_data")
    SYM(scan_image, "zbar_scan_image")
    SYM(first_symbol, "zbar_image_first_symbol")
    SYM(symbol_next, "zbar_symbol_next")
    SYM(symbol_data, "zbar_symbol_get_data")
    SYM(symbol_length, "zbar_symbol_get_data_length")
    SYM(symbol_type, "zbar_symbol_get_type")
    SYM(image_destroy, "zbar_image_destroy")
#undef SYM
    return 1;
}

int32_t sinty_qr_decode_available(void) {
    return load_zbar();
}

static const char *symbol_kind(int type) {
    switch (type) {
    case 64: return "qr";
    case 13: return "ean13";
    case 8: return "ean8";
    case 12: return "upca";
    case 128: return "code128";
    default: return NULL;
    }
}

static void result_add(sinty_qr_result *result, const char *data, unsigned length) {
    if (result->count == result->capacity) {
        int32_t capacity = result->capacity == 0 ? 4 : result->capacity * 2;
        char **items = realloc(result->items, (size_t)capacity * sizeof(char *));
        if (items == NULL)
            return;
        result->items = items;
        result->capacity = capacity;
    }
    char *copy = malloc((size_t)length + 1);
    if (copy == NULL)
        return;
    memcpy(copy, data, length);
    copy[length] = '\0';
    result->items[result->count++] = copy;
}

static void *decode_gray(const uint8_t *gray, uint64_t length, int32_t width, int32_t height, int all) {
    sinty_qr_result *result = calloc(1, sizeof(sinty_qr_result));
    if (result == NULL)
        return NULL;
    if (gray == NULL || width <= 0 || height <= 0 ||
        length < (uint64_t)width * (uint64_t)height || !load_zbar())
        return result;
    size_t size = (size_t)width * (size_t)height;
    void *scanner = zb.scanner_create();
    zb.scanner_config(scanner, 0, 0, 0);
    zb.scanner_config(scanner, 64, 0, 1);
    if (all) {
        zb.scanner_config(scanner, 13, 0, 1);
        zb.scanner_config(scanner, 8, 0, 1);
        zb.scanner_config(scanner, 12, 0, 1);
        zb.scanner_config(scanner, 128, 0, 1);
    }
    void *image = zb.image_create();
    zb.image_set_format(image, (unsigned long)('Y' | ('8' << 8) | ('0' << 16) | ((unsigned long)'0' << 24)));
    zb.image_set_size(image, (unsigned)width, (unsigned)height);
    uint8_t *copy = malloc(size);
    if (copy != NULL) {
        memcpy(copy, gray, size);
        zb.image_set_data(image, copy, (unsigned long)size, NULL);
        if (zb.scan_image(scanner, image) > 0) {
            for (const void *s = zb.first_symbol(image); s != NULL; s = zb.symbol_next(s)) {
                const char *data = zb.symbol_data(s);
                unsigned symbol_length = zb.symbol_length(s);
                const char *kind = symbol_kind(zb.symbol_type(s));
                if (data == NULL || symbol_length == 0 || kind == NULL || (!all && zb.symbol_type(s) != 64))
                    continue;
                if (all)
                    result_add(result, kind, (unsigned)strlen(kind));
                result_add(result, data, symbol_length);
            }
        }
    }
    zb.image_destroy(image);
    zb.scanner_destroy(scanner);
    free(copy);
    return result;
}

void *sinty_qr_decode_gray(const uint8_t *gray, uint64_t length, int32_t width, int32_t height) {
    return decode_gray(gray, length, width, height, 0);
}

void *sinty_qr_decode_symbols(const uint8_t *gray, uint64_t length, int32_t width, int32_t height) {
    return decode_gray(gray, length, width, height, 1);
}

int32_t sinty_qr_result_count(void *handle) {
    sinty_qr_result *result = handle;
    return result == NULL ? 0 : result->count;
}

const char *sinty_qr_result_item(void *handle, int32_t index) {
    sinty_qr_result *result = handle;
    if (result == NULL || index < 0 || index >= result->count)
        return "";
    return result->items[index];
}

void sinty_qr_result_free(void *handle) {
    sinty_qr_result *result = handle;
    if (result == NULL)
        return;
    for (int32_t i = 0; i < result->count; i++)
        free(result->items[i]);
    free(result->items);
    free(result);
}

static uint8_t *scale_gray(const uint8_t *gray, int32_t width, int32_t height, int32_t to_width, int32_t to_height) {
    uint8_t *out = malloc((size_t)to_width * (size_t)to_height);
    if (out == NULL)
        return NULL;
    for (int32_t y = 0; y < to_height; y++) {
        int32_t top = (int32_t)((int64_t)y * height / to_height);
        int32_t bottom = (int32_t)((int64_t)(y + 1) * height / to_height);
        if (bottom <= top)
            bottom = top + 1;
        for (int32_t x = 0; x < to_width; x++) {
            int32_t left = (int32_t)((int64_t)x * width / to_width);
            int32_t right = (int32_t)((int64_t)(x + 1) * width / to_width);
            uint32_t sum = 0;
            if (right <= left)
                right = left + 1;
            for (int32_t sy = top; sy < bottom; sy++)
                for (int32_t sx = left; sx < right; sx++)
                    sum += gray[(size_t)sy * (size_t)width + (size_t)sx];
            out[(size_t)y * (size_t)to_width + (size_t)x] = (uint8_t)(sum / (uint32_t)((bottom - top) * (right - left)));
        }
    }
    return out;
}

static sinty_qr_result *decode_either(uint8_t *gray, int32_t width, int32_t height, int all) {
    size_t size = (size_t)width * (size_t)height;
    sinty_qr_result *result = decode_gray(gray, size, width, height, all);
    if (!all || result == NULL || result->count > 0)
        return result;
    sinty_qr_result_free(result);
    for (size_t i = 0; i < size; i++)
        gray[i] = (uint8_t)(255 - gray[i]);
    return decode_gray(gray, size, width, height, 1);
}

static void *decode_pixels(const uint8_t *pixels, uint64_t length, int32_t width, int32_t height,
                           uint64_t stride, int32_t alpha, int32_t resize, int all) {
    if (pixels == NULL || width <= 0 || height <= 0 || stride < (uint64_t)width * 4 ||
        length < stride * (uint64_t)(height - 1) + (uint64_t)width * 4)
        return NULL;
    uint8_t *gray = malloc((size_t)width * (size_t)height);
    if (gray == NULL)
        return NULL;
    for (int32_t y = 0; y < height; y++) {
        const uint8_t *row = pixels + stride * (uint64_t)y;
        for (int32_t x = 0; x < width; x++) {
            const uint8_t *p = row + (size_t)x * 4;
            int luma = (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000;
            if (alpha)
                luma = (luma * p[3] + 255 * (255 - p[3])) / 255;
            gray[(size_t)y * (size_t)width + (size_t)x] = (uint8_t)luma;
        }
    }
    int32_t longest = width > height ? width : height;
    if (resize && longest > 2400) {
        int32_t to_width = (int32_t)((int64_t)width * 2400 / longest);
        int32_t to_height = (int32_t)((int64_t)height * 2400 / longest);
        if (to_width < 1)
            to_width = 1;
        if (to_height < 1)
            to_height = 1;
        uint8_t *smaller = scale_gray(gray, width, height, to_width, to_height);
        free(gray);
        if (smaller == NULL)
            return NULL;
        gray = smaller;
        width = to_width;
        height = to_height;
    }
    uint8_t *larger = resize && longest < 400 ? scale_gray(gray, width, height, width * 3, height * 3) : NULL;
    sinty_qr_result *result = decode_either(gray, width, height, all);
    if (larger != NULL && (result == NULL || result->count == 0)) {
        sinty_qr_result_free(result);
        result = decode_either(larger, width * 3, height * 3, all);
    }
    free(larger);
    free(gray);
    return result;
}

void *sinty_qr_decode_pixels(const uint8_t *pixels, uint64_t length, int32_t width, int32_t height,
                             uint64_t stride, int32_t alpha, int32_t resize) {
    return decode_pixels(pixels, length, width, height, stride, alpha, resize, 1);
}

void *sinty_qr_decode_qr_pixels(const uint8_t *pixels, uint64_t length, int32_t width, int32_t height,
                                uint64_t stride, int32_t alpha, int32_t resize) {
    return decode_pixels(pixels, length, width, height, stride, alpha, resize, 0);
}
