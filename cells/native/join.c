#include <foundation/runtime.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    size_t room;
    size_t length;
    char data[];
} sinty_join;

/* Starts a text of a known size; the parts are put together as they are, also when one ends inside a character. */
void *sinty_cells_join_new(uint64_t room)
{
    sinty_join *join = malloc(sizeof(*join) + (size_t)room);
    if (join == NULL)
        return NULL;
    join->room = (size_t)room;
    join->length = 0;
    return join;
}

void sinty_cells_join_add(void *data, const fdn_string *part)
{
    sinty_join *join = data;
    if (join == NULL || part->length > join->room - join->length)
        return;
    memcpy(join->data + join->length, part->data, part->length);
    join->length += part->length;
}

void sinty_cells_join_end(void *data, fdn_string *result)
{
    sinty_join *join = data;
    if (join == NULL)
        return;
    if (join->length > 0) {
        fdn_string source = fdn_string_static(join->data, join->length);
        *result = foundation_runtime_string_copy(&source);
    }
    free(join);
}
