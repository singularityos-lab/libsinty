#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "ptrmap.h"

struct slot {
	const void *key;
	void *value;
	int state;
};

enum { SLOT_EMPTY, SLOT_FULL, SLOT_GONE };

struct SintyPtrMap {
	struct slot *slots;
	size_t capacity;
	size_t count;
	size_t used;
	SintyDestroyFunc value_destroy;
};

static size_t
hash_pointer(const void *key)
{
	uint64_t value = (uint64_t) (uintptr_t) key;
	value ^= value >> 33;
	value *= 0xff51afd7ed558ccdull;
	value ^= value >> 33;
	return (size_t) value;
}

SintyPtrMap *
sinty_ptrmap_new(SintyDestroyFunc value_destroy)
{
	SintyPtrMap *map = calloc(1, sizeof *map);
	if (!map)
		return NULL;
	map->value_destroy = value_destroy;
	return map;
}

void
sinty_ptrmap_free(SintyPtrMap *map)
{
	if (!map)
		return;
	for (size_t i = 0; i < map->capacity; i++)
		if (map->slots[i].state == SLOT_FULL && map->value_destroy)
			map->value_destroy(map->slots[i].value);
	free(map->slots);
	free(map);
}

static struct slot *
find_slot(const SintyPtrMap *map, const void *key)
{
	if (map->capacity == 0)
		return NULL;
	size_t mask = map->capacity - 1;
	size_t index = hash_pointer(key) & mask;
	for (size_t probe = 0; probe < map->capacity; probe++) {
		struct slot *slot = &map->slots[(index + probe) & mask];
		if (slot->state == SLOT_EMPTY)
			return NULL;
		if (slot->state == SLOT_FULL && slot->key == key)
			return slot;
	}
	return NULL;
}

static int
grow(SintyPtrMap *map)
{
	size_t capacity = map->capacity == 0 ? 16 : map->capacity * 2;
	if (map->count * 2 < map->capacity)
		capacity = map->capacity;
	struct slot *slots = calloc(capacity, sizeof *slots);
	if (!slots)
		return 0;
	size_t mask = capacity - 1;
	for (size_t i = 0; i < map->capacity; i++) {
		struct slot *old = &map->slots[i];
		if (old->state != SLOT_FULL)
			continue;
		size_t index = hash_pointer(old->key) & mask;
		while (slots[index].state == SLOT_FULL)
			index = (index + 1) & mask;
		slots[index] = *old;
	}
	free(map->slots);
	map->slots = slots;
	map->capacity = capacity;
	map->used = map->count;
	return 1;
}

void *
sinty_ptrmap_get(const SintyPtrMap *map, const void *key)
{
	if (!map)
		return NULL;
	struct slot *slot = find_slot(map, key);
	return slot ? slot->value : NULL;
}

int
sinty_ptrmap_has(const SintyPtrMap *map, const void *key)
{
	return map && find_slot(map, key) != NULL;
}

int
sinty_ptrmap_put(SintyPtrMap *map, const void *key, void *value)
{
	struct slot *found = find_slot(map, key);
	if (found) {
		void *old = found->value;
		found->value = value;
		if (old != value && map->value_destroy)
			map->value_destroy(old);
		return 1;
	}
	if ((map->used + 1) * 4 > map->capacity * 3 && !grow(map))
		return 0;
	size_t mask = map->capacity - 1;
	size_t index = hash_pointer(key) & mask;
	while (map->slots[index].state == SLOT_FULL)
		index = (index + 1) & mask;
	if (map->slots[index].state == SLOT_EMPTY)
		map->used++;
	map->slots[index] = (struct slot) { .key = key, .value = value, .state = SLOT_FULL };
	map->count++;
	return 1;
}

int
sinty_ptrmap_remove(SintyPtrMap *map, const void *key)
{
	if (!map)
		return 0;
	struct slot *slot = find_slot(map, key);
	if (!slot)
		return 0;
	void *value = slot->value;
	slot->state = SLOT_GONE;
	slot->key = NULL;
	slot->value = NULL;
	map->count--;
	if (map->value_destroy)
		map->value_destroy(value);
	return 1;
}

size_t
sinty_ptrmap_count(const SintyPtrMap *map)
{
	return map ? map->count : 0;
}

int
sinty_ptrmap_next(const SintyPtrMap *map, size_t *cursor, void **key, void **value)
{
	if (!map)
		return 0;
	while (*cursor < map->capacity) {
		struct slot *slot = &map->slots[(*cursor)++];
		if (slot->state != SLOT_FULL)
			continue;
		if (key)
			*key = (void *) slot->key;
		if (value)
			*value = slot->value;
		return 1;
	}
	return 0;
}

int
sinty_ptrlist_add(SintyPtrList *list, void *item)
{
	if (list->len == list->capacity) {
		size_t capacity = list->capacity == 0 ? 4 : list->capacity * 2;
		void **items = realloc(list->items, capacity * sizeof *items);
		if (!items)
			return 0;
		list->items = items;
		list->capacity = capacity;
	}
	list->items[list->len++] = item;
	return 1;
}

int
sinty_ptrlist_contains(const SintyPtrList *list, const void *item)
{
	for (size_t i = 0; i < list->len; i++)
		if (list->items[i] == item)
			return 1;
	return 0;
}

int
sinty_ptrlist_remove(SintyPtrList *list, const void *item)
{
	for (size_t i = 0; i < list->len; i++) {
		if (list->items[i] != item)
			continue;
		memmove(&list->items[i], &list->items[i + 1], (list->len - i - 1) * sizeof *list->items);
		list->len--;
		return 1;
	}
	return 0;
}

void
sinty_ptrlist_free(void *data)
{
	SintyPtrList *list = data;
	if (!list)
		return;
	free(list->items);
	free(list);
}
