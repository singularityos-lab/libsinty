#define _GNU_SOURCE
#include <errno.h>
#include <foundation/runtime.h>
#include <locale.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void sinty_values_give(fdn_string *result, const char *data, size_t length);

static char *copy_of(const fdn_string *value)
{
    char *copy = malloc(value->length + 1);
    if (copy) {
        memcpy(copy, value->data, value->length);
        copy[value->length] = 0;
    }
    return copy;
}

_Bool sinty_values_unsigned(const fdn_string *value, int32_t base, uint64_t *result)
{
    char *copy = copy_of(value), *end = copy;
    *result = 0;
    if (!copy)
        return 0;
    errno = 0;
    unsigned long long found = strtoull(copy, &end, base);
    _Bool whole = end != copy && *end == 0 && errno == 0;
    if (end != copy)
        *result = found;
    free(copy);
    return whole;
}

static locale_t locale_of(const char *language)
{
    char name[64];
    locale_t found = 0;
    size_t length = strlen(language);
    if (length == 0 || length > 50)
        return 0;
    memcpy(name, language, length);
    memcpy(name + length, ".UTF-8", 7);
    found = newlocale(LC_COLLATE_MASK | LC_CTYPE_MASK, name, 0);
    if (!found) {
        memcpy(name + length, ".utf8", 6);
        found = newlocale(LC_COLLATE_MASK | LC_CTYPE_MASK, name, 0);
    }
    return found;
}

/* The key of strxfrm with every byte written as the character of its number, which keeps the order and is a valid text. */
void sinty_values_collation_key(const fdn_string *value, const fdn_string *language, fdn_string *result)
{
    char *text = copy_of(value), *wanted = copy_of(language), *key = NULL, *out = NULL;
    locale_t rules = wanted ? locale_of(wanted) : 0;
    if (text) {
        size_t length = rules ? strxfrm_l(NULL, text, 0, rules) : strxfrm(NULL, text, 0), used = 0;
        key = malloc(length + 1);
        out = malloc(length * 2 + 1);
        if (key && out) {
            if (rules)
                strxfrm_l(key, text, length + 1, rules);
            else
                strxfrm(key, text, length + 1);
            for (const unsigned char *at = (const unsigned char *)key; *at; at++) {
                if (*at < 128) {
                    out[used++] = (char)*at;
                } else {
                    out[used++] = (char)(0xc0 | *at >> 6);
                    out[used++] = (char)(0x80 | (*at & 63));
                }
            }
            sinty_values_give(result, out, used);
        }
    }
    if (rules)
        freelocale(rules);
    free(text);
    free(wanted);
    free(key);
    free(out);
}
