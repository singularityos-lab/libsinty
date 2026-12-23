#include <stdint.h>

/* Applies the four bytes of a frame key to the bytes of a payload. */
void sinty_websocket_mask(void *data, uint64_t from, uint64_t length, uint32_t key) {
    uint8_t *bytes = (uint8_t *) data + from;
    const uint8_t parts[4] = { (uint8_t) (key >> 24), (uint8_t) (key >> 16), (uint8_t) (key >> 8), (uint8_t) key };
    for (uint64_t at = 0; at < length; at++) bytes[at] ^= parts[at & 3];
}
