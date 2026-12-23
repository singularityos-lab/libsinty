#define _GNU_SOURCE
#include <arpa/nameser.h>
#include <foundation/runtime.h>
#include <resolv.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int read_short(const uint8_t *at) { return at[0] << 8 | at[1]; }

static int collect(const char *domain, char *out, size_t size) {
    struct __res_state state;
    memset(&state, 0, sizeof state);
    if (res_ninit(&state) != 0) return -1;
    uint8_t answer[8192];
    int length = res_nquery(&state, domain, ns_c_in, ns_t_mx, answer, sizeof answer);
    res_nclose(&state);
    if (length < 12) return -1;
    if (length > (int)sizeof answer) length = sizeof answer;
    const uint8_t *end = answer + length;
    const uint8_t *at = answer + 12;
    int questions = read_short(answer + 4);
    int answers = read_short(answer + 6);
    size_t used = 0;
    while (questions-- > 0) {
        int skipped = dn_skipname(at, end);
        if (skipped < 0 || end - at < skipped + 4) return -1;
        at += skipped + 4;
    }
    while (answers-- > 0) {
        int skipped = dn_skipname(at, end);
        if (skipped < 0 || end - at < skipped + 10) return -1;
        at += skipped;
        int kind = read_short(at);
        int data = read_short(at + 8);
        at += 10;
        if (end - at < data) return -1;
        char name[1025];
        if (kind == ns_t_mx && data > 2 && dn_expand(answer, end, at + 2, name, sizeof name) >= 0) {
            int written = snprintf(out + used, size - used, "%d %s\n", read_short(at), name);
            if (written < 0 || (size_t)written >= size - used) break;
            used += (size_t)written;
        }
        at += data;
    }
    return (int)used;
}

int32_t sinty_names_mail(const fdn_string *domain, fdn_string *result) {
    char *name = strndup(domain->data != NULL ? domain->data : "", domain->length);
    char written[8192];
    int length = name != NULL ? collect(name, written, sizeof written) : -1;
    free(name);
    if (length < 0) return -1;
    fdn_string plain = fdn_string_static(written, (size_t)length);
    *result = foundation_runtime_string_copy(&plain);
    return 0;
}
