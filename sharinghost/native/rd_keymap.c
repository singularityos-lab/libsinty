#define _GNU_SOURCE
#include "rd_keymap.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RD_MAX_LEVELS 8
#define RD_MAX_MASKS 16

bool
rd_keysym_is_text (xkb_keysym_t keysym)
{
    uint32_t c = xkb_keysym_to_utf32 (keysym);
    return c >= 0x20 && c != 0x7f;
}

static xkb_mod_mask_t
lock_mods (struct xkb_keymap *keymap)
{
    xkb_mod_mask_t mask = 0;
    const char *names[] = { XKB_MOD_NAME_CAPS, XKB_MOD_NAME_NUM };
    for (unsigned i = 0; i < RD_COUNT (names); i++) {
        xkb_mod_index_t index = xkb_keymap_mod_get_index (keymap, names[i]);
        if (index != XKB_MOD_INVALID)
            mask |= 1u << index;
    }
    return mask;
}

static bool
best_mask (struct xkb_keymap *keymap, xkb_keycode_t keycode, xkb_layout_index_t layout, xkb_level_index_t level,
           xkb_mod_mask_t locks, xkb_mod_mask_t *mask)
{
    xkb_mod_mask_t masks[RD_MAX_MASKS];
    size_t n = xkb_keymap_key_get_mods_for_level (keymap, keycode, layout, level, masks, RD_MAX_MASKS);
    int best = -1;
    unsigned best_score = UINT_MAX;

    for (size_t i = 0; i < n; i++) {
        unsigned score = (unsigned) __builtin_popcount (masks[i] & ~locks) + ((masks[i] & locks) != 0 ? 16 : 0);
        if (score < best_score) {
            best_score = score;
            best = (int) i;
        }
    }
    if (best < 0)
        return false;
    *mask = masks[best];
    return true;
}

static xkb_mod_mask_t
level_mods (struct xkb_keymap *keymap, xkb_keycode_t keycode, xkb_layout_index_t layout)
{
    xkb_mod_mask_t all = 0;
    xkb_level_index_t levels = xkb_keymap_num_levels_for_key (keymap, keycode, layout);
    for (xkb_level_index_t l = 0; l < levels; l++) {
        xkb_mod_mask_t masks[RD_MAX_MASKS];
        size_t n = xkb_keymap_key_get_mods_for_level (keymap, keycode, layout, l, masks, RD_MAX_MASKS);
        for (size_t i = 0; i < n; i++)
            all |= masks[i];
    }
    return all;
}

static bool
find_in_layout (struct xkb_keymap *keymap, xkb_keysym_t keysym, xkb_layout_index_t layout, xkb_mod_mask_t locks,
                RdKeyTarget *target)
{
    xkb_keycode_t min = xkb_keymap_min_keycode (keymap);
    xkb_keycode_t max = xkb_keymap_max_keycode (keymap);

    for (xkb_level_index_t level = 0; level < RD_MAX_LEVELS; level++) {
        for (xkb_keycode_t kc = min; kc <= max; kc++) {
            if (layout >= xkb_keymap_num_layouts_for_key (keymap, kc))
                continue;
            if (level >= xkb_keymap_num_levels_for_key (keymap, kc, layout))
                continue;
            const xkb_keysym_t *syms = NULL;
            int n = xkb_keymap_key_get_syms_by_level (keymap, kc, layout, level, &syms);
            if (n != 1 || syms[0] != keysym)
                continue;
            xkb_mod_mask_t mask;
            if (!best_mask (keymap, kc, layout, level, locks, &mask))
                continue;
            target->keycode = kc;
            target->layout = layout;
            target->level = level;
            target->mods = mask;
            target->level_mods = level_mods (keymap, kc, layout);
            return true;
        }
    }
    return false;
}

bool
rd_keymap_find (struct xkb_keymap *keymap, xkb_keysym_t keysym, xkb_layout_index_t prefer, RdKeyTarget *target)
{
    if (keymap == NULL || keysym == XKB_KEY_NoSymbol)
        return false;
    xkb_layout_index_t layouts = xkb_keymap_num_layouts (keymap);
    xkb_mod_mask_t locks = lock_mods (keymap);

    if (prefer < layouts && find_in_layout (keymap, keysym, prefer, locks, target))
        return true;
    for (xkb_layout_index_t layout = 0; layout < layouts; layout++) {
        if (layout != prefer && find_in_layout (keymap, keysym, layout, locks, target))
            return true;
    }
    return false;
}

static ssize_t
symbols_end (const char *text)
{
    const char *start = strstr (text, "xkb_symbols");
    if (start == NULL)
        return -1;
    const char *open = strchr (start, '{');
    if (open == NULL)
        return -1;
    int depth = 0;
    bool quoted = false;
    for (const char *p = open; *p != '\0'; p++) {
        if (*p == '"' && (p == open || p[-1] != '\\'))
            quoted = !quoted;
        if (quoted)
            continue;
        if (*p == '{') {
            depth++;
        } else if (*p == '}') {
            depth--;
            if (depth == 0)
                return p - text;
        }
    }
    return -1;
}

char *
rd_keymap_add_keysyms (const char *text, struct xkb_keymap *keymap, const xkb_keysym_t *keysyms, int n_keysyms)
{
    ssize_t end = symbols_end (text);
    if (end < 0 || n_keysyms <= 0)
        return NULL;

    RdBytes extra = { 0 };
    int added = 0;
    xkb_keycode_t min = xkb_keymap_min_keycode (keymap);
    xkb_keycode_t kc = xkb_keymap_max_keycode (keymap);
    for (; kc >= min && added < n_keysyms; kc--) {
        const char *name = xkb_keymap_key_get_name (keymap, kc);
        if (name == NULL || xkb_keymap_num_layouts_for_key (keymap, kc) != 0)
            continue;
        char sym[64];
        if (xkb_keysym_get_name (keysyms[added], sym, sizeof (sym)) <= 0)
            break;
        char line[160];
        snprintf (line, sizeof (line), "    key <%s> { [ %s ] };\n", name, sym);
        rd_bytes_text (&extra, line);
        added++;
    }
    if (added < n_keysyms) {
        rd_bytes_clear (&extra);
        return NULL;
    }

    RdBytes out = { 0 };
    rd_bytes_add (&out, text, (size_t) end);
    rd_bytes_add (&out, extra.data, extra.len);
    rd_bytes_text (&out, text + end);
    rd_bytes_clear (&extra);
    return rd_bytes_take_text (&out);
}

char *
rd_keymap_normalize (struct xkb_context *context, const char *text)
{
    struct xkb_keymap *keymap = xkb_keymap_new_from_string (context, text, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                            XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (keymap == NULL)
        return NULL;
    char *raw = xkb_keymap_get_as_string (keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    char *copy = rd_strdup (raw);
    free (raw);
    xkb_keymap_unref (keymap);
    return copy;
}

static uint32_t
next_code (const char **text)
{
    const uint8_t *p = (const uint8_t *) *text;
    unsigned more = p[0] < 0x80 ? 0 : p[0] < 0xe0 ? 1 : p[0] < 0xf0 ? 2 : 3;
    uint32_t code = more == 0 ? p[0] : p[0] & (0x3fu >> more);
    unsigned i = 1;
    for (; i <= more && (p[i] & 0xc0) == 0x80; i++)
        code = code << 6 | (p[i] & 0x3f);
    *text += i;
    return code;
}

char *
rd_keymap_type_text (const char *keymap_text, const char *text)
{
    struct xkb_context *context = xkb_context_new (XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
    struct xkb_keymap *keymap = xkb_keymap_new_from_string (context, keymap_text, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                            XKB_KEYMAP_COMPILE_NO_FLAGS);
    RdBytes out = { 0 };
    if (keymap == NULL) {
        xkb_context_unref (context);
        return rd_bytes_take_text (&out);
    }
    struct xkb_state *state = xkb_state_new (keymap);
    const char *p = text;
    while (*p != '\0') {
        xkb_keysym_t sym = xkb_utf32_to_keysym (next_code (&p));
        RdKeyTarget target;
        if (!rd_keymap_find (keymap, sym, 0, &target)) {
            rd_bytes_text (&out, "?");
            continue;
        }
        xkb_state_update_mask (state, target.mods, 0, 0, 0, 0, target.layout);
        char buf[16];
        xkb_state_key_get_utf8 (state, target.keycode, buf, sizeof (buf));
        rd_bytes_text (&out, buf);
    }
    xkb_state_unref (state);
    xkb_keymap_unref (keymap);
    xkb_context_unref (context);
    return rd_bytes_take_text (&out);
}
