#ifndef SINTY_STREAMS_STREAM_H
#define SINTY_STREAMS_STREAM_H

#include <foundation/runtime.h>
#include <stddef.h>
#include <stdint.h>

#define SINTY_FAILED (-1)
#define SINTY_WANTS_INPUT (-2)
#define SINTY_WANTS_OUTPUT (-3)

char *sinty_streams_text(const fdn_string *value);
void sinty_streams_give(fdn_string *result, const char *value, size_t length);
uint64_t sinty_certificate_retain(uint64_t handle);
void sinty_certificate_release(uint64_t handle);
uint64_t sinty_streams_adopt(int input, int output, int kind);

#endif
