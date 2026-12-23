#define _GNU_SOURCE
#include <foundation/runtime.h>
#include <stdlib.h>
#include <string.h>

int32_t sinty_platform_set_environment(const fdn_string *name, const fdn_string *value, int32_t replace) {
    char *key = strndup(name->data ? name->data : "", name->length);
    char *text = strndup(value->data ? value->data : "", value->length);
    int32_t done = key && text && setenv(key, text, replace) == 0;
    free(key);
    free(text);
    return done;
}

void sinty_platform_unset_environment(const fdn_string *name) {
    char *key = strndup(name->data ? name->data : "", name->length);
    if (key) unsetenv(key);
    free(key);
}
