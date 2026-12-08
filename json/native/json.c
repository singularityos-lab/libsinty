#define _GNU_SOURCE
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int format_double(double value, char *out, size_t size) {
    static locale_t c_locale = (locale_t)0;
    if (c_locale == (locale_t)0) {
        c_locale = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    }
    locale_t previous = uselocale(c_locale);
    int length = snprintf(out, size, "%.17g", value);
    uselocale(previous);
    if (length < 0 || (size_t)length >= size) {
        return 0;
    }
    if (strchr(out, '.') == NULL && strchr(out, 'e') == NULL &&
        (size_t)length + 2 < size) {
        out[length] = '.';
        out[length + 1] = '0';
        out[length + 2] = '\0';
        length += 2;
    }
    return length;
}

uint64_t sinty_json_double_length(double value) {
    char out[64];
    return (uint64_t)format_double(value, out, sizeof out);
}

uint64_t sinty_json_double_byte(double value, uint64_t index) {
    char out[64];
    int length = format_double(value, out, sizeof out);
    if (index >= (uint64_t)length) {
        return 0;
    }
    return (uint64_t)(unsigned char)out[index];
}
