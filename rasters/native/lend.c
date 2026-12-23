#include <stdint.h>

void *sinty_samples_data(uint64_t handle, uint64_t index);
uint64_t sinty_samples_length(uint64_t handle);
uint64_t sinty_samples_retain(uint64_t handle);
void sinty_samples_release(uint64_t handle);
uint64_t sinty_samples_lend(void *data, uint32_t unit, uint64_t length, uint64_t owner, void (*release)(uint64_t));

float *sinty_floats_mutable_data(uint64_t handle);
uint64_t sinty_floats_length(uint64_t handle);
uint64_t sinty_floats_new(uint64_t length);
uint64_t sinty_floats_share(uint64_t handle);
void sinty_floats_free(uint64_t handle);
uint64_t sinty_floats_lend(float *data, uint64_t length, uint64_t owner, void (*release)(uint64_t));

uint64_t sinty_rasters_floats(uint64_t samples) {
    uint64_t length = samples == 0 ? 0 : sinty_samples_length(samples);
    if (length == 0) {
        return sinty_floats_new(0);
    }
    return sinty_floats_lend(sinty_samples_data(samples, 0), length, sinty_samples_retain(samples), sinty_samples_release);
}

uint64_t sinty_rasters_samples(uint64_t floats) {
    uint64_t length = sinty_floats_length(floats);
    return sinty_samples_lend(sinty_floats_mutable_data(floats), sizeof(float), length, sinty_floats_share(floats), sinty_floats_free);
}
