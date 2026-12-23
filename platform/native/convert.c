#define _GNU_SOURCE
#include <errno.h>
#include <foundation/runtime.h>
#include <iconv.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Converts bytes between charsets. Returns a block to free with sinty_platform_release, or NULL; the number
 * left in *length is the size, or an errno. */
uint8_t *sinty_platform_convert(const uint8_t *data, uint64_t size, const fdn_string *to, const fdn_string *from, uint64_t *length) {
    char *target = strndup(to->data ? to->data : "", to->length);
    char *source = strndup(from->data ? from->data : "", from->length);
    iconv_t handle = target && source ? iconv_open(target, source) : (iconv_t)-1;
    int problem = errno;
    free(target);
    free(source);
    *length = (uint64_t)problem;
    if (handle == (iconv_t)-1) return NULL;
    size_t room = (size_t)size * 2 + 16, left = (size_t)size, used = 0;
    char *input = (char *)data, *output = malloc(room);
    int flushing = 0;
    problem = ENOMEM;
    while (output) {
        char *at = output + used;
        size_t space = room - used;
        size_t result = flushing ? iconv(handle, NULL, NULL, &at, &space) : iconv(handle, &input, &left, &at, &space);
        used = (size_t)(at - output);
        if (result != (size_t)-1) {
            if (flushing) {
                iconv_close(handle);
                *length = used;
                return (uint8_t *)output;
            }
            flushing = 1;
            continue;
        }
        if (errno != E2BIG) {
            problem = errno;
            break;
        }
        room *= 2;
        char *grown = realloc(output, room);
        if (!grown) break;
        output = grown;
    }
    free(output);
    iconv_close(handle);
    *length = (uint64_t)problem;
    return NULL;
}

void sinty_platform_release(uint8_t *data) { free(data); }
