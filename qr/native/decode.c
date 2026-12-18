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

void *sinty_qr_decode_gray(const uint8_t *gray, uint64_t length, int32_t width, int32_t height) {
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
                if (data != NULL && symbol_length > 0 && zb.symbol_type(s) == 64)
                    result_add(result, data, symbol_length);
            }
        }
    }
    zb.image_destroy(image);
    zb.scanner_destroy(scanner);
    free(copy);
    return result;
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
