#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t owners;
    uint64_t length;
    uint64_t room;
    uint32_t unit;
    union {
        float *singles;
        double *doubles;
        char *bytes;
    } at;
    uint64_t owner;
    void (*release)(uint64_t);
} run;

static run *of(uint64_t handle) {
    if (handle == 0) {
        fputs("null reference\n", stderr);
        abort();
    }
    return (run *)(uintptr_t)handle;
}

static void reach(const run *list, uint64_t index) {
    if (index >= list->length) {
        fprintf(stderr, "position %llu outside %llu numbers\n", (unsigned long long)index, (unsigned long long)list->length);
        abort();
    }
}

uint64_t sinty_samples_new(uint32_t unit, uint64_t length) {
    run *list = calloc(1, sizeof *list);
    if (list == NULL) {
        abort();
    }
    list->owners = 1;
    list->unit = unit;
    list->length = length;
    list->room = length;
    list->at.bytes = calloc(length ? length : 1, unit);
    if (list->at.bytes == NULL) {
        abort();
    }
    return (uint64_t)(uintptr_t)list;
}

uint64_t sinty_samples_lend(void *data, uint32_t unit, uint64_t length, uint64_t owner, void (*release)(uint64_t)) {
    run *list = calloc(1, sizeof *list);
    if (list == NULL) {
        abort();
    }
    list->owners = 1;
    list->unit = unit;
    list->length = length;
    list->room = length;
    list->at.bytes = data;
    list->owner = owner;
    list->release = release;
    return (uint64_t)(uintptr_t)list;
}

static void give_back(run *list) {
    if (list->release != NULL) {
        list->release(list->owner);
        list->release = NULL;
    } else {
        free(list->at.bytes);
    }
}

uint64_t sinty_samples_retain(uint64_t handle) {
    if (handle != 0) {
        __atomic_add_fetch(&of(handle)->owners, 1, __ATOMIC_RELAXED);
    }
    return handle;
}

void sinty_samples_release(uint64_t handle) {
    if (handle == 0) {
        return;
    }
    run *list = of(handle);
    if (__atomic_sub_fetch(&list->owners, 1, __ATOMIC_ACQ_REL) == 0) {
        give_back(list);
        free(list);
    }
}

uint64_t sinty_samples_length(uint64_t handle) {
    return of(handle)->length;
}

double sinty_samples_single(uint64_t handle, uint64_t index) {
    const run *list = of(handle);
    reach(list, index);
    return list->at.singles[index];
}

void sinty_samples_set_single(uint64_t handle, uint64_t index, double value) {
    run *list = of(handle);
    reach(list, index);
    list->at.singles[index] = (float)value;
}

double sinty_samples_double(uint64_t handle, uint64_t index) {
    const run *list = of(handle);
    reach(list, index);
    return list->at.doubles[index];
}

void sinty_samples_set_double(uint64_t handle, uint64_t index, double value) {
    run *list = of(handle);
    reach(list, index);
    list->at.doubles[index] = value;
}

void sinty_samples_resize(uint64_t handle, uint64_t length) {
    run *list = of(handle);
    if (length > list->room) {
        uint64_t room = list->room * 2 > length ? list->room * 2 : length;
        char *bytes = list->release != NULL ? malloc(room * list->unit) : realloc(list->at.bytes, room * list->unit);
        if (bytes == NULL) {
            abort();
        }
        if (list->release != NULL) {
            memcpy(bytes, list->at.bytes, list->length * list->unit);
            give_back(list);
        }
        list->at.bytes = bytes;
        list->room = room;
    }
    if (length > list->length) {
        memset(list->at.bytes + list->length * list->unit, 0, (length - list->length) * list->unit);
    }
    list->length = length;
}

void sinty_samples_copy(uint64_t target, uint64_t at, uint64_t source, uint64_t from, uint64_t count) {
    run *to = of(target);
    const run *list = of(source);
    if (count == 0) {
        return;
    }
    if (at + count > to->length || from + count > list->length || to->unit != list->unit) {
        fputs("a copy outside the numbers\n", stderr);
        abort();
    }
    memmove(to->at.bytes + at * to->unit, list->at.bytes + from * to->unit, count * to->unit);
}

void sinty_samples_fill(uint64_t handle, uint64_t from, uint64_t count, double value) {
    run *list = of(handle);
    if (from + count > list->length) {
        fputs("a fill outside the numbers\n", stderr);
        abort();
    }
    for (uint64_t i = from; i < from + count; i++) {
        if (list->unit == sizeof(float)) {
            list->at.singles[i] = (float)value;
        } else {
            list->at.doubles[i] = value;
        }
    }
}

void *sinty_samples_data(uint64_t handle, uint64_t index) {
    run *list = of(handle);
    return list->at.bytes + index * list->unit;
}

void sinty_samples_append(uint64_t handle, const void *data, uint64_t count) {
    run *list = of(handle);
    const uint64_t at = list->length;
    sinty_samples_resize(handle, at + count);
    if (count > 0) {
        memcpy(list->at.bytes + at * list->unit, data, count * list->unit);
    }
}
