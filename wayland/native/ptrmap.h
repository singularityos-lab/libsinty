#ifndef SINTY_PTRMAP_H
#define SINTY_PTRMAP_H

#include <stddef.h>

#include "connection.h"

typedef struct SintyPtrMap SintyPtrMap;

SintyPtrMap *sinty_ptrmap_new(SintyDestroyFunc value_destroy);
void sinty_ptrmap_free(SintyPtrMap *map);
void *sinty_ptrmap_get(const SintyPtrMap *map, const void *key);
int sinty_ptrmap_has(const SintyPtrMap *map, const void *key);
int sinty_ptrmap_put(SintyPtrMap *map, const void *key, void *value);
int sinty_ptrmap_remove(SintyPtrMap *map, const void *key);
size_t sinty_ptrmap_count(const SintyPtrMap *map);
int sinty_ptrmap_next(const SintyPtrMap *map, size_t *cursor, void **key, void **value);

typedef struct {
	void **items;
	size_t len;
	size_t capacity;
} SintyPtrList;

int sinty_ptrlist_add(SintyPtrList *list, void *item);
int sinty_ptrlist_contains(const SintyPtrList *list, const void *item);
int sinty_ptrlist_remove(SintyPtrList *list, const void *item);
void sinty_ptrlist_free(void *list);

#endif
