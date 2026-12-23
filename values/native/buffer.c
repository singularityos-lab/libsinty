#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void sinty_values_give(fdn_string *result, const char *data, size_t length);

typedef struct {
    atomic_int owners;
    size_t unit;
    size_t length;
    size_t room;
    unsigned char *data;
} buffer;

static buffer *of(uint64_t handle)
{
    return (buffer *)(uintptr_t)handle;
}

uint64_t sinty_values_buffer_new(uint64_t unit, uint64_t length)
{
    buffer *b = calloc(1, sizeof *b);
    if (!b)
        abort();
    b->owners = 1;
    b->unit = unit;
    b->length = b->room = length;
    b->data = length ? calloc(length, unit) : NULL;
    if (length && !b->data)
        abort();
    return (uint64_t)(uintptr_t)b;
}

uint64_t sinty_values_buffer_retain(uint64_t handle)
{
    if (handle)
        atomic_fetch_add(&of(handle)->owners, 1);
    return handle;
}

void sinty_values_buffer_release(uint64_t handle)
{
    buffer *b = of(handle);
    if (!b || atomic_fetch_sub(&b->owners, 1) != 1)
        return;
    free(b->data);
    free(b);
}

uint64_t sinty_values_buffer_length(uint64_t handle)
{
    return handle ? of(handle)->length : 0;
}

void sinty_values_buffer_resize(uint64_t handle, uint64_t length)
{
    buffer *b = of(handle);
    if (!b)
        return;
    if (length > b->room) {
        size_t room = b->room ? b->room * 2 : 16;
        while (room < length)
            room *= 2;
        b->data = realloc(b->data, room * b->unit);
        if (!b->data)
            abort();
        b->room = room;
    }
    if (length > b->length)
        memset(b->data + b->length * b->unit, 0, (length - b->length) * b->unit);
    b->length = length;
}

void sinty_values_buffer_copy(uint64_t handle, uint64_t at, uint64_t source, uint64_t from, uint64_t count)
{
    buffer *b = of(handle), *s = of(source);
    if (!b || !s || count == 0 || from >= s->length)
        return;
    if (count > s->length - from)
        count = s->length - from;
    if (at + count > b->length)
        sinty_values_buffer_resize(handle, at + count);
    memmove(b->data + at * b->unit, s->data + from * b->unit, count * b->unit);
}

void *sinty_values_buffer_data(uint64_t handle)
{
    return handle ? of(handle)->data : NULL;
}

uint8_t sinty_values_buffer_byte(uint64_t handle, uint64_t index)
{
    buffer *b = of(handle);
    return b && index < b->length ? b->data[index] : 0;
}

void sinty_values_buffer_set_byte(uint64_t handle, uint64_t index, uint8_t value)
{
    buffer *b = of(handle);
    if (b && index < b->length)
        b->data[index] = value;
}

void sinty_values_buffer_append_text(uint64_t handle, const fdn_string *value)
{
    buffer *b = of(handle);
    if (!b || value->length == 0)
        return;
    size_t at = b->length;
    sinty_values_buffer_resize(handle, at + value->length);
    memcpy(b->data + at, value->data, value->length);
}

void sinty_values_buffer_append_raw(uint64_t handle, const uint8_t *data, uint64_t length)
{
    buffer *b = of(handle);
    if (!b || length == 0)
        return;
    size_t at = b->length;
    sinty_values_buffer_resize(handle, at + length);
    memcpy(b->data + at, data, length);
}

void sinty_values_buffer_text(uint64_t handle, uint64_t from, uint64_t count, fdn_string *result)
{
    buffer *b = of(handle);
    if (!b || from >= b->length)
        return;
    if (count > b->length - from)
        count = b->length - from;
    sinty_values_give(result, (const char *)b->data + from, count);
}

_Bool sinty_values_buffer_same(uint64_t left, uint64_t right)
{
    buffer *a = of(left), *b = of(right);
    if (!a || !b)
        return a == b;
    return a->length == b->length && (a->length == 0 || memcmp(a->data, b->data, a->length * a->unit) == 0);
}

int32_t sinty_values_buffer_compare(uint64_t left, uint64_t right)
{
    buffer *a = of(left), *b = of(right);
    size_t la = a ? a->length : 0, lb = b ? b->length : 0, common = la < lb ? la : lb;
    int order = common ? memcmp(a->data, b->data, common) : 0;
    if (order)
        return order < 0 ? -1 : 1;
    return la == lb ? 0 : la < lb ? -1 : 1;
}

uint32_t sinty_values_buffer_hash(uint64_t handle)
{
    buffer *b = of(handle);
    uint32_t hash = 5381;
    for (size_t i = 0; b && i < b->length; i++)
        hash = hash * 33 + (uint32_t)(int32_t)(signed char)b->data[i];
    return hash;
}
