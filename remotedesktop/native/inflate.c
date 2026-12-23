#define _GNU_SOURCE
#include <stdint.h>
#include <stdlib.h>
#include <zlib.h>

uint64_t sinty_remote_inflater_new(void) {
    z_stream *made = calloc(1, sizeof *made);
    if (made == NULL) return 0;
    if (inflateInit(made) != Z_OK) {
        free(made);
        return 0;
    }
    return (uint64_t)(uintptr_t)made;
}

void sinty_remote_inflater_free(uint64_t handle) {
    z_stream *stream = (z_stream *)(uintptr_t)handle;
    if (stream == NULL) return;
    inflateEnd(stream);
    free(stream);
}

/* Returns 0 to go on, 1 at the end of the data and -1 for damaged data. */
int32_t sinty_remote_inflater_step(uint64_t handle, const uint8_t *source, uint32_t length, uint8_t *target,
                                   uint32_t room, uint32_t *used, uint32_t *written) {
    z_stream *stream = (z_stream *)(uintptr_t)handle;
    *used = 0;
    *written = 0;
    if (stream == NULL) return -1;
    stream->next_in = (Bytef *)source;
    stream->avail_in = length;
    stream->next_out = target;
    stream->avail_out = room;
    int result = inflate(stream, Z_NO_FLUSH);
    *used = length - stream->avail_in;
    *written = room - stream->avail_out;
    if (result == Z_STREAM_END) return 1;
    if (result == Z_OK || result == Z_BUF_ERROR) return 0;
    return -1;
}
