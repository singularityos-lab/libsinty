#ifndef SINGULARITY_IME_H
#define SINGULARITY_IME_H

#include <stdint.h>
#include "connection.h"

#define SINGULARITY_IME_SHIFT (1u << 0)
#define SINGULARITY_IME_CTRL (1u << 1)
#define SINGULARITY_IME_ALT (1u << 2)
#define SINGULARITY_IME_SUPER (1u << 3)

typedef void (*SingularityImeKeyFunc)(unsigned int key, unsigned int keysym, const char *text,
                                          int pressed, unsigned int modifiers, void *data);
typedef void (*SingularityImeStateFunc)(int active, const char *surrounding,
                                        unsigned int cursor, unsigned int purpose, unsigned int hint, void *data);
typedef void (*SingularityImePointerFunc)(double x, double y, void *data);

int singularity_ime_start(void *owner,
                               SingularityImeKeyFunc key, void *kd, SintyDestroyFunc free_key,
                               SingularityImeStateFunc state, void *sd, SintyDestroyFunc free_state,
                               SingularityImePointerFunc click, void *pd, SintyDestroyFunc free_click);
int singularity_ime_owns(void *owner);
void singularity_ime_stop(void *owner);
void singularity_ime_set_grab(int grab);
void singularity_ime_forward_key(unsigned int key, int pressed);
uint32_t singularity_keysym_to_unicode(unsigned int keysym);
int singularity_ime_key_forwarded(unsigned int key);
void singularity_ime_preedit(const char *text, int cursor_begin, int cursor_end);
void singularity_ime_replace(unsigned int delete_before, unsigned int delete_after, const char *text);
void singularity_ime_popup_show(const uint8_t *pixels, int width, int height, int stride, int scale);
void singularity_ime_popup_hide(void);

#endif
