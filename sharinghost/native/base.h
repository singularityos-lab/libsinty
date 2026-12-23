#ifndef SINTY_SHARING_BASE_H
#define SINTY_SHARING_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define RD_MIN(a, b) ((a) < (b) ? (a) : (b))
#define RD_MAX(a, b) ((a) > (b) ? (a) : (b))
#define RD_CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define RD_COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define rd_new(type, n) ((type *) rd_alloc(sizeof(type) * (size_t) (n)))

/// A list of pointers that owns none of them.
typedef struct {
    void **items;
    unsigned len;
    unsigned room;
} RdList;

/// A growing array of integers.
typedef struct {
    int *data;
    unsigned len;
    unsigned room;
} RdInts;

/// A growing run of bytes, also used for text.
typedef struct {
    uint8_t *data;
    size_t len;
    size_t room;
} RdBytes;

/// A small map from numbers to pointers.
typedef struct {
    uint32_t *keys;
    void **values;
    unsigned len;
    unsigned room;
} RdMap;

void *rd_alloc(size_t size);
char *rd_strdup(const char *text);
bool rd_same(const char *a, const char *b);
void rd_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

void rd_list_add(RdList *list, void *item);
void rd_list_remove_at(RdList *list, unsigned index);
bool rd_list_remove(RdList *list, void *item);
void rd_list_clear(RdList *list);

void rd_ints_add(RdInts *ints, const int *values, unsigned count);
void rd_ints_clear(RdInts *ints);

void rd_bytes_resize(RdBytes *bytes, size_t size);
void rd_bytes_add(RdBytes *bytes, const void *data, size_t size);
void rd_bytes_text(RdBytes *bytes, const char *text);
void rd_bytes_clear(RdBytes *bytes);
char *rd_bytes_take_text(RdBytes *bytes);

bool rd_map_has(const RdMap *map, uint32_t key);
void *rd_map_get(const RdMap *map, uint32_t key);
void rd_map_set(RdMap *map, uint32_t key, void *value);
void *rd_map_take(RdMap *map, uint32_t key);
void rd_map_clear(RdMap *map);

#endif
