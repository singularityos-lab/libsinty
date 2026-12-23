#define _GNU_SOURCE
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
    atomic_uint shares;
} octets;

static octets *from_handle(uint64_t handle) {
    return (octets *)(uintptr_t)handle;
}

uint64_t sinty_octets_new(uint64_t length) {
    octets *list = calloc(1, sizeof(octets));
    if (list == NULL) {
        return 0;
    }
    list->data = calloc(length == 0 ? 1 : length, 1);
    if (list->data == NULL) {
        free(list);
        return 0;
    }
    list->length = length;
    list->capacity = length == 0 ? 1 : length;
    return (uint64_t)(uintptr_t)list;
}

static int reserve(octets *list, uint64_t wanted) {
    if (wanted <= list->capacity) {
        return 1;
    }
    uint64_t grown = list->capacity * 2;
    if (grown < wanted) {
        grown = wanted;
    }
    uint8_t *data = realloc(list->data, grown);
    if (data == NULL) {
        return 0;
    }
    list->data = data;
    list->capacity = grown;
    return 1;
}

int32_t sinty_octets_resize(uint64_t handle, uint64_t length) {
    octets *list = from_handle(handle);
    if (list == NULL || !reserve(list, length)) {
        return 0;
    }
    if (length > list->length) {
        memset(list->data + list->length, 0, length - list->length);
    }
    list->length = length;
    return 1;
}

int32_t sinty_octets_append(
    uint64_t handle,
    const uint8_t *data,
    uint64_t length
) {
    octets *list = from_handle(handle);
    if (list == NULL || !reserve(list, list->length + length)) {
        return 0;
    }
    if (length > 0) {
        memmove(list->data + list->length, data, length);
    }
    list->length += length;
    return 1;
}

uint64_t sinty_octets_share(uint64_t handle) {
    octets *list = from_handle(handle);
    if (list != NULL) {
        atomic_fetch_add(&list->shares, 1);
    }
    return handle;
}

void sinty_octets_free(uint64_t handle) {
    octets *list = from_handle(handle);
    if (list == NULL || atomic_fetch_sub(&list->shares, 1) > 0) {
        return;
    }
    free(list->data);
    free(list);
}

uint64_t sinty_octets_length(uint64_t handle) {
    octets *list = from_handle(handle);
    return list == NULL ? 0 : list->length;
}

uint32_t sinty_octets_at(uint64_t handle, uint64_t index) {
    octets *list = from_handle(handle);
    if (list == NULL || index >= list->length) {
        return 0;
    }
    return list->data[index];
}

void sinty_octets_set(uint64_t handle, uint64_t index, uint32_t value) {
    octets *list = from_handle(handle);
    if (list != NULL && index < list->length) {
        list->data[index] = (uint8_t)value;
    }
}

uint8_t *sinty_octets_data(uint64_t handle) {
    octets *list = from_handle(handle);
    return list == NULL ? NULL : list->data;
}

int32_t sinty_cpu_count(void) {
    cpu_set_t set;
    CPU_ZERO(&set);
    if (sched_getaffinity(0, sizeof(set), &set) == 0) {
        int count = CPU_COUNT(&set);
        if (count > 0) {
            return count;
        }
    }
    long online = sysconf(_SC_NPROCESSORS_ONLN);
    return online > 0 ? (int32_t)online : 1;
}

uint8_t *sinty_octets_data_at(uint64_t handle, uint64_t offset) {
    octets *list = from_handle(handle);
    if (list == NULL || offset > list->length) {
        return NULL;
    }
    return list->data + offset;
}
