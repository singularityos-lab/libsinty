#ifndef SINTY_KEYCHAIN_TRANSPORT_H
#define SINTY_KEYCHAIN_TRANSPORT_H

#include <stdint.h>

uint8_t *sinty_transfer_buffer(uint64_t size);
uint8_t *sinty_transfer_buffer_at(uint8_t *data, uint64_t offset);
void sinty_transfer_buffer_free(uint8_t *data, uint64_t size);
uint64_t sinty_transfer_new(void);
uint64_t sinty_transfer_copy(uint64_t handle);
void sinty_transfer_free(uint64_t handle);
uint64_t sinty_transfer_public(uint64_t handle);
int32_t sinty_transfer_agree(uint64_t handle, const uint8_t *peer, uint64_t size);
uint64_t sinty_transfer_seal(uint64_t handle, const uint8_t *data, uint64_t size);
uint64_t sinty_transfer_open(uint64_t handle, const uint8_t *data, uint64_t size);
const uint8_t *sinty_transfer_result_data(uint64_t handle);
uint64_t sinty_transfer_result_size(uint64_t handle);
void sinty_transfer_result_free(uint64_t handle);

#endif
