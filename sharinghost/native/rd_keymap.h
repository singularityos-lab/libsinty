#pragma once

#include "base.h"
#include <xkbcommon/xkbcommon.h>

typedef struct {
    xkb_keycode_t keycode;
    xkb_layout_index_t layout;
    xkb_level_index_t level;
    xkb_mod_mask_t mods;
    xkb_mod_mask_t level_mods;
} RdKeyTarget;

bool rd_keysym_is_text (xkb_keysym_t keysym);
bool rd_keymap_find (struct xkb_keymap *keymap, xkb_keysym_t keysym, xkb_layout_index_t prefer,
                         RdKeyTarget *target);
char *rd_keymap_add_keysyms (const char *text, struct xkb_keymap *keymap, const xkb_keysym_t *keysyms,
                              int n_keysyms);
char *rd_keymap_normalize (struct xkb_context *context, const char *text);
char *rd_keymap_type_text (const char *keymap_text, const char *text);
