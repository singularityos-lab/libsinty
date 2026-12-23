#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <foundation/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void give(fdn_string *result, const char *value)
{
    fdn_string found = fdn_string_static(value, strlen(value));
    *result = foundation_runtime_string_copy(&found);
}

int32_t sinty_platform_temporary_file(const fdn_string *folder, const fdn_string *pattern, fdn_string *path, fdn_string *problem)
{
    char *wanted = NULL;
    if (asprintf(&wanted, "%.*s/%.*s", (int)folder->length, folder->data, (int)pattern->length, pattern->data) < 0)
        return ENOMEM;
    char *marks = strstr(wanted + folder->length, "XXXXXX");
    int file = marks ? mkostemps(wanted, (int)strlen(marks + 6), O_CLOEXEC) : -1;
    int error = marks ? errno : EINVAL;
    if (file >= 0) {
        close(file);
        give(path, wanted);
        error = 0;
    } else {
        give(problem, strerror(error));
    }
    free(wanted);
    return error;
}

int32_t sinty_platform_rename(const fdn_string *from, const fdn_string *to, fdn_string *problem)
{
    char *source = strndup(from->data ? from->data : "", from->length), *target = strndup(to->data ? to->data : "", to->length);
    int error = !source || !target ? ENOMEM : rename(source, target) == 0 ? 0 : errno;
    free(source);
    free(target);
    if (error)
        give(problem, strerror(error));
    return error;
}
