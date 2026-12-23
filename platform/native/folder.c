#define _GNU_SOURCE
#include <errno.h>
#include <foundation/runtime.h>
#include <stdlib.h>
#include <string.h>

/* Makes a private folder whose name ends the pattern (six X) with something free. Returns 0 or an errno. */
int32_t sinty_platform_temporary_folder(const fdn_string *pattern, fdn_string *path) {
    char *name = strndup(pattern->data ? pattern->data : "", pattern->length);
    if (!name) return ENOMEM;
    int32_t failure = mkdtemp(name) ? 0 : errno;
    if (!failure) {
        fdn_string made = fdn_string_static(name, strlen(name));
        *path = foundation_runtime_string_copy(&made);
    }
    free(name);
    return failure;
}
