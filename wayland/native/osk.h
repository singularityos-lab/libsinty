#ifndef SINGULARITY_OSK_H
#define SINGULARITY_OSK_H

#include <stdint.h>

#define SINGULARITY_OSK_SHIFT (1u << 0)
#define SINGULARITY_OSK_CTRL (1u << 1)
#define SINGULARITY_OSK_ALT (1u << 2)
#define SINGULARITY_OSK_SUPER (1u << 3)

int singularity_osk_set_layout(const char *layout, const char *variant);
void singularity_osk_press(unsigned int evdev_code, unsigned int modifiers);
int singularity_osk_lookup(unsigned int keysym, unsigned int level);
uint32_t singularity_osk_label(unsigned int evdev_code, int shifted);

#endif
