#include <foundation/runtime.h>
#include <stdint.h>

/* Hands over the bytes between two places as they are, also when they cut a character. */
void sinty_cells_raw_slice(const fdn_string *value, uint64_t start, uint64_t end, fdn_string *result)
{
    if (end > value->length || start >= end)
        return;
    fdn_string source = fdn_string_static(value->data + start, (size_t)(end - start));
    *result = foundation_runtime_string_copy(&source);
}
