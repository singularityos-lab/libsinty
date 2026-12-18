#ifndef SINGULARITY_VKBD_H
#define SINGULARITY_VKBD_H

#include <stdint.h>

int singularity_typing_set_layout(const char *layout, const char *variant);
int singularity_typing_ready(void);
int singularity_typing_has_key(uint32_t cp);
int singularity_typing_upload(const char *custom);
void singularity_typing_press_layout(uint32_t cp);
void singularity_typing_press_code(unsigned int code);
void singularity_typing_flush(void);

#endif
