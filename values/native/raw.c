#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <stdint.h>
#include <string.h>

void sinty_values_give(fdn_string *result, const char *data, size_t length);

/* Returns the length of the character at the start of the data, or 0 when it is not a character. */
static size_t whole_character(const unsigned char *data, size_t length)
{
    unsigned char first = data[0];
    size_t need = first < 0x80 ? 1 : first >= 0xc2 && first <= 0xdf ? 2 : (first & 0xf0) == 0xe0 ? 3 : first >= 0xf0 && first <= 0xf4 ? 4 : 0;
    if (need == 0 || need > length)
        return 0;
    for (size_t i = 1; i < need; i++)
        if ((data[i] & 0xc0) != 0x80)
            return 0;
    if ((first == 0xe0 && data[1] < 0xa0) || (first == 0xed && data[1] > 0x9f) || (first == 0xf0 && data[1] < 0x90) || (first == 0xf4 && data[1] > 0x8f))
        return 0;
    return need;
}

void sinty_values_raw_text(const void *data, uint64_t from, uint64_t length, fdn_string *result)
{
    const char *start = length ? (const char *)data + from : "";
    sinty_values_give(result, start, strnlen(start, length));
}

int32_t sinty_values_raw_compare(const void *left, uint64_t left_at, const void *right, uint64_t right_at, uint64_t count)
{
    return count ? memcmp((const char *)left + left_at, (const char *)right + right_at, count) : 0;
}

/* Returns where the first broken byte is, or the length when there is none. */
uint64_t sinty_values_broken_at(const fdn_string *value, uint64_t from)
{
    const unsigned char *data = (const unsigned char *)value->data;
    uint64_t at = from;
    while (at < value->length) {
        size_t step = whole_character(data + at, value->length - at);
        if (step == 0 || data[at] == 0)
            break;
        at += step;
    }
    return at;
}
