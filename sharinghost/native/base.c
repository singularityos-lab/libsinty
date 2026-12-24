#define _GNU_SOURCE
#include "base.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/// Returns zeroed memory; the process ends when there is none.
void *rd_alloc(size_t size) {
    void *memory = calloc(1, size > 0 ? size : 1);
    if (memory == NULL) abort();
    return memory;
}

static void *grow(void *memory, size_t size) {
    void *grown = realloc(memory, size);
    if (grown == NULL) abort();
    return grown;
}

/// Copies text; nothing stays nothing.
char *rd_strdup(const char *text) {
    if (text == NULL) return NULL;
    size_t size = strlen(text) + 1;
    return memcpy(rd_alloc(size), text, size);
}

/// Compares two texts, either of which may be missing.
bool rd_same(const char *a, const char *b) {
    if (a == NULL || b == NULL) return a == b;
    return strcmp(a, b) == 0;
}

/// Writes one line to the standard error.
void rd_log(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

void rd_list_add(RdList *list, void *item) {
    if (list->len == list->room) {
        list->room = list->room * 2 + 8;
        list->items = grow(list->items, list->room * sizeof(void *));
    }
    list->items[list->len++] = item;
}

void rd_list_remove_at(RdList *list, unsigned index) {
    if (index >= list->len) return;
    memmove(list->items + index, list->items + index + 1, (list->len - index - 1) * sizeof(void *));
    list->len--;
}

bool rd_list_remove(RdList *list, void *item) {
    for (unsigned i = 0; i < list->len; i++) {
        if (list->items[i] != item) continue;
        rd_list_remove_at(list, i);
        return true;
    }
    return false;
}

void rd_list_clear(RdList *list) {
    free(list->items);
    memset(list, 0, sizeof(*list));
}

void rd_ints_add(RdInts *ints, const int *values, unsigned count) {
    if (ints->len + count > ints->room) {
        ints->room = (ints->len + count) * 2 + 16;
        ints->data = grow(ints->data, ints->room * sizeof(int));
    }
    memcpy(ints->data + ints->len, values, count * sizeof(int));
    ints->len += count;
}

void rd_ints_clear(RdInts *ints) {
    free(ints->data);
    memset(ints, 0, sizeof(*ints));
}

void rd_bytes_resize(RdBytes *bytes, size_t size) {
    if (size > bytes->room) {
        bytes->room = size * 2 + 64;
        bytes->data = grow(bytes->data, bytes->room);
    }
    bytes->len = size;
}

void rd_bytes_add(RdBytes *bytes, const void *data, size_t size) {
    size_t used = bytes->len;
    rd_bytes_resize(bytes, used + size);
    if (size > 0) memcpy(bytes->data + used, data, size);
}

void rd_bytes_text(RdBytes *bytes, const char *text) {
    rd_bytes_add(bytes, text, strlen(text));
}

void rd_bytes_clear(RdBytes *bytes) {
    free(bytes->data);
    memset(bytes, 0, sizeof(*bytes));
}

/// Hands over the bytes as terminated text and leaves them empty.
char *rd_bytes_take_text(RdBytes *bytes) {
    rd_bytes_add(bytes, "", 1);
    char *text = (char *) bytes->data;
    memset(bytes, 0, sizeof(*bytes));
    return text;
}

static unsigned map_index(const RdMap *map, uint32_t key) {
    unsigned index = 0;
    while (index < map->len && map->keys[index] != key) index++;
    return index;
}

bool rd_map_has(const RdMap *map, uint32_t key) {
    return map_index(map, key) < map->len;
}

void *rd_map_get(const RdMap *map, uint32_t key) {
    unsigned index = map_index(map, key);
    return index < map->len ? map->values[index] : NULL;
}

void rd_map_set(RdMap *map, uint32_t key, void *value) {
    unsigned index = map_index(map, key);
    if (index == map->len) {
        if (map->len == map->room) {
            map->room = map->room * 2 + 8;
            map->keys = grow(map->keys, map->room * sizeof(uint32_t));
            map->values = grow(map->values, map->room * sizeof(void *));
        }
        map->keys[map->len++] = key;
    }
    map->values[index] = value;
}

void *rd_map_take(RdMap *map, uint32_t key) {
    unsigned index = map_index(map, key);
    if (index >= map->len) return NULL;
    void *value = map->values[index];
    map->len--;
    map->keys[index] = map->keys[map->len];
    map->values[index] = map->values[map->len];
    return value;
}

void rd_map_clear(RdMap *map) {
    free(map->keys);
    free(map->values);
    memset(map, 0, sizeof(*map));
}
