#define _GNU_SOURCE
#include <errno.h>
#include <foundation/runtime.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

static locale_t plain_locale(void)
{
    static locale_t shared;
    if (!shared)
        shared = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    return shared;
}

static locale_t text_locale(void)
{
    static locale_t shared;
    if (!shared)
        shared = newlocale(LC_CTYPE_MASK, "C.UTF-8", (locale_t)0);
    return shared ? shared : plain_locale();
}

static int decode(const unsigned char *s, size_t left, uint32_t *code)
{
    if (left == 0)
        return 0;
    if (s[0] < 0x80) {
        *code = s[0];
        return 1;
    }
    int n = s[0] >= 0xf0 && s[0] < 0xf5 ? 4 : s[0] >= 0xe0 ? 3 : s[0] >= 0xc2 ? 2 : 0;
    if (n == 0 || s[0] >= 0xf5 || (size_t)n > left)
        return 0;
    uint32_t value = s[0] & (0x7f >> n);
    for (int i = 1; i < n; i++) {
        if ((s[i] & 0xc0) != 0x80)
            return 0;
        value = value << 6 | (s[i] & 0x3f);
    }
    if ((n == 3 && value < 0x800) || (n == 4 && value < 0x10000) || value > 0x10ffff || (value >= 0xd800 && value < 0xe000))
        return 0;
    *code = value;
    return n;
}

static int encode(uint32_t code, char *out)
{
    if (code < 0x80) {
        out[0] = (char)code;
        return 1;
    }
    if (code < 0x800) {
        out[0] = (char)(0xc0 | code >> 6);
        out[1] = (char)(0x80 | (code & 0x3f));
        return 2;
    }
    if (code < 0x10000) {
        out[0] = (char)(0xe0 | code >> 12);
        out[1] = (char)(0x80 | (code >> 6 & 0x3f));
        out[2] = (char)(0x80 | (code & 0x3f));
        return 3;
    }
    out[0] = (char)(0xf0 | code >> 18);
    out[1] = (char)(0x80 | (code >> 12 & 0x3f));
    out[2] = (char)(0x80 | (code >> 6 & 0x3f));
    out[3] = (char)(0x80 | (code & 0x3f));
    return 4;
}

void sinty_values_give(fdn_string *result, const char *data, size_t length)
{
    size_t at = 0;
    uint32_t code;
    while (at < length) {
        int n = decode((const unsigned char *)data + at, length - at, &code);
        if (n == 0)
            break;
        at += (size_t)n;
    }
    char *fixed = NULL;
    if (at < length) {
        fixed = malloc(length * 3 + 1);
        if (!fixed)
            return;
        size_t used = at;
        memcpy(fixed, data, at);
        while (at < length) {
            int n = decode((const unsigned char *)data + at, length - at, &code);
            if (n == 0) {
                memcpy(fixed + used, "\xef\xbf\xbd", 3);
                used += 3;
                at++;
            } else {
                memcpy(fixed + used, data + at, (size_t)n);
                used += (size_t)n;
                at += (size_t)n;
            }
        }
        data = fixed;
        length = used;
    }
    fdn_string source = fdn_string_static(data, length);
    *result = foundation_runtime_string_copy(&source);
    free(fixed);
}

/* Hands over the bytes as they are, also when they are only a part of a character. */
static void give_raw(fdn_string *result, const char *data, size_t length)
{
    fdn_string source = fdn_string_static(data, length);
    *result = foundation_runtime_string_copy(&source);
}

static char *text_of(const fdn_string *value)
{
    return strndup(value->data ? value->data : "", value->length);
}

int32_t sinty_values_find_last(const fdn_string *value, const fdn_string *part, int32_t from)
{
    int64_t least = from < 0 ? from + (int64_t)value->length : from;
    if (part->length > value->length || least < 0)
        return -1;
    for (int64_t at = (int64_t)(value->length - part->length); at >= least; at--)
        if (part->length == 0 || memcmp(value->data + at, part->data, part->length) == 0)
            return (int32_t)at;
    return -1;
}

void sinty_values_case(const fdn_string *value, _Bool upper, fdn_string *result)
{
    char *out = malloc(value->length * 4 + 1);
    size_t used = 0, at = 0;
    if (!out)
        return;
    while (at < value->length) {
        uint32_t code = 0;
        int n = decode((const unsigned char *)value->data + at, value->length - at, &code);
        if (n == 0)
            break;
        at += (size_t)n;
        if (code < 0x80)
            code = upper ? (code >= 'a' && code <= 'z' ? code - 32 : code) : (code >= 'A' && code <= 'Z' ? code + 32 : code);
        else
            code = upper ? (uint32_t)towupper_l((wint_t)code, text_locale()) : (uint32_t)towlower_l((wint_t)code, text_locale());
        used += (size_t)encode(code, out + used);
    }
    sinty_values_give(result, out, used);
    free(out);
}

void sinty_values_ascii_case(const fdn_string *value, _Bool upper, fdn_string *result)
{
    char *out = malloc(value->length + 1);
    if (!out)
        return;
    for (size_t i = 0; i < value->length; i++) {
        char c = value->data[i];
        out[i] = upper ? (c >= 'a' && c <= 'z' ? c - 32 : c) : (c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    give_raw(result, out, value->length);
    free(out);
}

void sinty_values_byte_text(uint8_t value, fdn_string *result)
{
    char one = (char)value;
    give_raw(result, &one, 1);
}

void sinty_values_replace(const fdn_string *value, const fdn_string *old, const fdn_string *fresh, fdn_string *result)
{
    size_t count = 0, at = 0;
    if (old->length > 0) {
        while (at + old->length <= value->length) {
            const char *found = memmem(value->data + at, value->length - at, old->data, old->length);
            if (!found)
                break;
            count++;
            at = (size_t)(found - value->data) + old->length;
        }
    }
    if (count == 0) {
        sinty_values_give(result, value->data ? value->data : "", value->length);
        return;
    }
    char *out = malloc(value->length + count * fresh->length + 1);
    if (!out)
        return;
    size_t used = 0;
    at = 0;
    while (at < value->length) {
        const char *found = memmem(value->data + at, value->length - at, old->data, old->length);
        size_t stop = found ? (size_t)(found - value->data) : value->length;
        memcpy(out + used, value->data + at, stop - at);
        used += stop - at;
        if (!found)
            break;
        if (fresh->length)
            memcpy(out + used, fresh->data, fresh->length);
        used += fresh->length;
        at = stop + old->length;
    }
    sinty_values_give(result, out, used);
    free(out);
}

int32_t sinty_values_real(const fdn_string *value, double *result)
{
    char *text = text_of(value), *end = NULL;
    if (!text)
        return 0;
    double found = strtod_l(text, &end, plain_locale());
    int32_t used = (int32_t)(end - text);
    if (used > 0)
        *result = found;
    free(text);
    return used;
}

int32_t sinty_values_long(const fdn_string *value, int32_t base, int64_t *result)
{
    char *text = text_of(value), *end = NULL;
    if (!text)
        return 0;
    long long found = strtoll(text, &end, base);
    int32_t used = (int32_t)(end - text);
    if (used > 0)
        *result = found;
    free(text);
    return used;
}

int32_t sinty_values_real_in_range(const fdn_string *value, double *result)
{
    errno = 0;
    int32_t used = sinty_values_real(value, result);
    return errno == ERANGE ? 0 : used;
}

int32_t sinty_values_long_in_range(const fdn_string *value, int32_t base, int64_t *result)
{
    errno = 0;
    int32_t used = sinty_values_long(value, base, result);
    return errno == ERANGE ? 0 : used;
}

void sinty_values_format_real(double value, const fdn_string *format, fdn_string *result)
{
    char *shape = text_of(format), *out = NULL;
    locale_t before = uselocale(plain_locale());
    int n = shape ? asprintf(&out, shape, value) : -1;
    uselocale(before);
    if (n >= 0)
        sinty_values_give(result, out, (size_t)n);
    if (n >= 0)
        free(out);
    free(shape);
}

void sinty_values_format_int(int64_t value, const fdn_string *format, fdn_string *result)
{
    char *shape = malloc(format->length + 3), *out = NULL;
    if (!shape || format->length == 0) {
        free(shape);
        return;
    }
    memcpy(shape, format->data, format->length - 1);
    shape[format->length - 1] = 'l';
    shape[format->length] = 'l';
    shape[format->length + 1] = format->data[format->length - 1];
    shape[format->length + 2] = 0;
    int n = asprintf(&out, shape, (long long)value);
    if (n >= 0) {
        sinty_values_give(result, out, (size_t)n);
        free(out);
    }
    free(shape);
}

int32_t sinty_values_rune_class(int32_t code, int32_t kind)
{
    wint_t c = (wint_t)code;
    switch (kind) {
    case 0: return iswalpha_l(c, text_locale()) != 0;
    case 1: return iswalnum_l(c, text_locale()) != 0;
    case 2: return iswspace_l(c, text_locale()) != 0;
    case 3: return iswpunct_l(c, text_locale()) != 0;
    case 4: return iswupper_l(c, text_locale()) != 0;
    case 5: return iswlower_l(c, text_locale()) != 0;
    case 6: return (int32_t)towupper_l(c, text_locale());
    case 7: return (int32_t)towlower_l(c, text_locale());
    case 8: return iswcntrl_l(c, text_locale()) != 0;
    case 9: return iswprint_l(c, text_locale()) != 0;
    default: {
        locale_t before = uselocale(text_locale());
        int width = wcwidth((wchar_t)code);
        uselocale(before);
        return kind == 10 ? width == 2 : code > 0 && width == 0;
    }
    }
}

int32_t sinty_values_collate(const fdn_string *left, const fdn_string *right)
{
    char *a = text_of(left), *b = text_of(right);
    int32_t order = a && b ? strcoll(a, b) : 0;
    free(a);
    free(b);
    return order;
}

uint32_t sinty_values_hash(const fdn_string *value)
{
    uint32_t hash = 5381;
    for (size_t i = 0; i < value->length; i++)
        hash = hash * 33 + (uint32_t)(int32_t)(signed char)value->data[i];
    return hash;
}

void sinty_values_escape(const fdn_string *value, const fdn_string *kept, fdn_string *result)
{
    char *out = malloc(value->length * 4 + 1);
    size_t used = 0;
    if (!out)
        return;
    for (size_t i = 0; i < value->length; i++) {
        unsigned char c = (unsigned char)value->data[i];
        const char *plain = "\b\f\n\r\t\v\\\"", *names = "bfnrtv\\\"";
        const char *at = c ? strchr(plain, c) : NULL;
        if (kept->length && memchr(kept->data, c, kept->length))
            out[used++] = (char)c;
        else if (at) {
            out[used++] = '\\';
            out[used++] = names[at - plain];
        } else if (c < 32 || c >= 127)
            used += (size_t)sprintf(out + used, "\\%03o", c);
        else
            out[used++] = (char)c;
    }
    sinty_values_give(result, out, used);
    free(out);
}

void sinty_values_unescape(const fdn_string *value, fdn_string *result)
{
    char *out = malloc(value->length + 1);
    size_t used = 0, at = 0, size = value->length;
    const char *s = value->data;
    if (!out)
        return;
    while (at < size) {
        if (s[at] != '\\' || at + 1 >= size) {
            if (s[at] != '\\')
                out[used++] = s[at];
            at++;
            continue;
        }
        char c = s[at + 1];
        at += 2;
        const char *names = "bfnrtv", *plain = "\b\f\n\r\t\v";
        const char *found = c ? strchr(names, c) : NULL;
        if (c >= '0' && c <= '7') {
            int code = c - '0';
            for (int i = 0; i < 2 && at < size && s[at] >= '0' && s[at] <= '7'; i++)
                code = code * 8 + (s[at++] - '0');
            out[used++] = (char)code;
        } else
            out[used++] = found ? plain[found - names] : c;
    }
    sinty_values_give(result, out, used);
    free(out);
}
