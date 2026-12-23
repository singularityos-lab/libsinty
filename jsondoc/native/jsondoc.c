#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <locale.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int64_t sinty_jsondoc_whole(double value) {
    return (int64_t)value;
}

double sinty_jsondoc_real(int64_t value) {
    return (double)value;
}

double sinty_jsondoc_parse_real(const fdn_string *value) {
    static locale_t plain;
    if (plain == (locale_t)0) plain = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    char *copy = strndup(value->data ? value->data : "", value->length);
    double result = copy == NULL ? 0 : strtod_l(copy, NULL, plain);
    free(copy);
    return result;
}

int64_t sinty_jsondoc_parse_int(const fdn_string *value) {
    char *copy = strndup(value->data ? value->data : "", value->length);
    int64_t result = copy == NULL ? 0 : strtoll(copy, NULL, 10);
    free(copy);
    return result;
}
