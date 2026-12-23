#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int32_t *data;
    uint64_t length;
    atomic_uint shares;
} ints;

static ints *from_handle(uint64_t handle) {
    return (ints *)(uintptr_t)handle;
}

uint64_t sinty_ints_new(uint64_t length) {
    ints *list = calloc(1, sizeof(ints));
    if (list == NULL) {
        return 0;
    }
    if (length > 0) {
        list->data = calloc(length, sizeof(int32_t));
        if (list->data == NULL) {
            free(list);
            return 0;
        }
    }
    list->length = length;
    return (uint64_t)(uintptr_t)list;
}

uint64_t sinty_ints_share(uint64_t handle) {
    ints *list = from_handle(handle);
    if (list != NULL) {
        atomic_fetch_add(&list->shares, 1);
    }
    return handle;
}

void sinty_ints_free(uint64_t handle) {
    ints *list = from_handle(handle);
    if (list == NULL || atomic_fetch_sub(&list->shares, 1) > 0) {
        return;
    }
    free(list->data);
    free(list);
}

uint64_t sinty_ints_length(uint64_t handle) {
    ints *list = from_handle(handle);
    return list == NULL ? 0 : list->length;
}

int32_t sinty_ints_at(uint64_t handle, uint64_t index) {
    ints *list = from_handle(handle);
    if (list == NULL || index >= list->length) {
        return 0;
    }
    return list->data[index];
}

void sinty_ints_set(uint64_t handle, uint64_t index, int32_t value) {
    ints *list = from_handle(handle);
    if (list != NULL && index < list->length) {
        list->data[index] = value;
    }
}

void sinty_ints_fill(uint64_t handle, int32_t value) {
    ints *list = from_handle(handle);
    if (list == NULL) {
        return;
    }
    for (uint64_t i = 0; i < list->length; i++) {
        list->data[i] = value;
    }
}

void sinty_ints_copy_range(
    uint64_t target,
    uint64_t at,
    uint64_t source,
    uint64_t from,
    uint64_t count
) {
    ints *dst = from_handle(target);
    ints *src = from_handle(source);
    if (dst == NULL || src == NULL) {
        return;
    }
    if (from > src->length || at > dst->length) {
        return;
    }
    if (count > src->length - from) {
        count = src->length - from;
    }
    if (count > dst->length - at) {
        count = dst->length - at;
    }
    memmove(dst->data + at, src->data + from, count * sizeof(int32_t));
}

const int32_t *sinty_ints_data(uint64_t handle) {
    ints *list = from_handle(handle);
    return list == NULL ? NULL : list->data;
}

int32_t *sinty_ints_mutable_data(uint64_t handle) {
    ints *list = from_handle(handle);
    return list == NULL ? NULL : list->data;
}

int32_t *sinty_ints_address(uint64_t handle, uint64_t index) {
    ints *list = from_handle(handle);
    if (list == NULL || index > list->length) {
        return NULL;
    }
    return list->data + index;
}
