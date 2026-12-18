#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <xkbcommon/xkbcommon.h>

#include <wayland-client.h>
#include <stdio.h>
#include "connection.h"

#include "virtual-keyboard-unstable-v1-client-protocol.h"
#include "vkbd.h"

static struct zwp_virtual_keyboard_manager_v1 *vk_manager = NULL;
static struct zwp_virtual_keyboard_v1 *vkbd = NULL;
static struct wl_display *wl_disp = NULL;
static uint32_t key_time = 0;

static void reg_global(void *data, struct wl_registry *r, uint32_t name,
                       const char *iface, uint32_t ver) {
    (void) data; (void) ver;
    if (strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name) == 0) {
        vk_manager = wl_registry_bind(
            r, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
    }
}
static void reg_remove(void *data, struct wl_registry *r, uint32_t name) {
    (void) data; (void) r; (void) name;
}
static const struct wl_registry_listener reg_listener = { reg_global, reg_remove };

typedef struct {
    uint32_t cp;
    unsigned int code;
    uint32_t mask;
} LayoutKey;

static struct xkb_context *xkb_ctx = NULL;
static char *layout_text = NULL;
static LayoutKey *layout_keys = NULL;
static size_t layout_key_count = 0;
static size_t layout_key_capacity = 0;

static size_t layout_key_slot(uint32_t cp) {
    size_t low = 0;
    size_t high = layout_key_count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (layout_keys[middle].cp < cp) low = middle + 1;
        else high = middle;
    }
    return low;
}

static int layout_key_insert(uint32_t cp, uint32_t code, xkb_mod_mask_t mask) {
    size_t slot = layout_key_slot(cp);
    if (slot < layout_key_count && layout_keys[slot].cp == cp) return 1;
    if (layout_key_count == layout_key_capacity) {
        size_t capacity = layout_key_capacity == 0 ? 256 : layout_key_capacity * 2;
        LayoutKey *grown = realloc(layout_keys, capacity * sizeof *grown);
        if (grown == NULL) return 0;
        layout_keys = grown;
        layout_key_capacity = capacity;
    }
    memmove(&layout_keys[slot + 1], &layout_keys[slot], (layout_key_count - slot) * sizeof *layout_keys);
    layout_keys[slot] = (LayoutKey) { .cp = cp, .code = code, .mask = mask };
    layout_key_count++;
    return 1;
}

static int memfd_with(const char *text, size_t *size_out) {
    size_t size = strlen(text) + 1;
    int fd = memfd_create("singularity-vkbd-keymap", MFD_CLOEXEC);
    if (fd < 0) return -1;
    if (ftruncate(fd, (off_t) size) < 0) { close(fd); return -1; }
    void *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) { close(fd); return -1; }
    memcpy(map, text, size);
    munmap(map, size);
    *size_out = size;
    return fd;
}

int singularity_typing_set_layout(const char *layout, const char *variant) {
    if (xkb_ctx == NULL) xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (xkb_ctx == NULL) return 0;
    struct xkb_rule_names names = {
        .layout = layout,
        .variant = variant,
    };
    struct xkb_keymap *keymap = xkb_keymap_new_from_names(xkb_ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (keymap == NULL) return 0;
    char *text = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    if (text == NULL) {
        xkb_keymap_unref(keymap);
        return 0;
    }
    layout_key_count = 0;
    xkb_keycode_t min = xkb_keymap_min_keycode(keymap);
    if (min < 8) min = 8;
    xkb_keycode_t max = xkb_keymap_max_keycode(keymap);
    if (max > 255) max = 255;
    for (xkb_keycode_t code = min; code <= max; code++) {
        xkb_level_index_t levels = xkb_keymap_num_levels_for_key(keymap, code, 0);
        for (xkb_level_index_t level = 0; level < levels; level++) {
            const xkb_keysym_t *syms = NULL;
            if (xkb_keymap_key_get_syms_by_level(keymap, code, 0, level, &syms) != 1) continue;
            uint32_t cp = syms[0] == XKB_KEY_Return ? '\n' : syms[0] == XKB_KEY_Tab ? '\t' : xkb_keysym_to_utf32(syms[0]);
            if (cp == 0) continue;
            size_t known = layout_key_slot(cp);
            if (known < layout_key_count && layout_keys[known].cp == cp) continue;
            xkb_mod_mask_t masks[4];
            size_t count = xkb_keymap_key_get_mods_for_level(keymap, code, 0, level, masks, 4);
            if (count == 0) continue;
            if (!layout_key_insert(cp, code - 8, masks[0])) {
                free(text);
                xkb_keymap_unref(keymap);
                return 0;
            }
        }
    }
    free(layout_text);
    layout_text = text;
    xkb_keymap_unref(keymap);
    return 1;
}

static LayoutKey *layout_key(uint32_t cp) {
    size_t slot = layout_key_slot(cp);
    if (slot >= layout_key_count || layout_keys[slot].cp != cp) return NULL;
    return &layout_keys[slot];
}

int singularity_typing_ready(void) {
    if (vkbd != NULL) return 1;
    wl_disp = sinty_wayland_display();
    if (wl_disp == NULL) return 0;
    if (wl_disp == NULL) return 0;
    if (vk_manager == NULL) {
        struct wl_registry *reg = wl_display_get_registry(wl_disp);
        wl_registry_add_listener(reg, &reg_listener, NULL);
        wl_display_roundtrip(wl_disp);
        wl_registry_destroy(reg);
    }
    if (vk_manager == NULL) {
        fprintf(stderr, "vkbd: compositor has no virtual keyboard manager\n");
        return 0;
    }
    struct wl_seat *seat = sinty_wayland_seat();
    if (seat == NULL) return 0;
    vkbd = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(vk_manager, seat);
    return vkbd != NULL;
}

int singularity_typing_has_key(uint32_t cp) {
    return layout_key(cp) != NULL;
}

int singularity_typing_upload(const char *custom) {
    const char *text = custom != NULL ? custom : layout_text;
    if (text == NULL || vkbd == NULL) return 0;
    size_t size = 0;
    int fd = memfd_with(text, &size);
    if (fd < 0) return 0;
    zwp_virtual_keyboard_v1_keymap(vkbd, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t) size);
    close(fd);
    zwp_virtual_keyboard_v1_modifiers(vkbd, 0, 0, 0, 0);
    wl_display_flush(wl_disp);
    return 1;
}

static void press(unsigned int code, uint32_t mask) {
    zwp_virtual_keyboard_v1_modifiers(vkbd, mask, 0, 0, 0);
    zwp_virtual_keyboard_v1_key(vkbd, key_time++, code, WL_KEYBOARD_KEY_STATE_PRESSED);
    zwp_virtual_keyboard_v1_key(vkbd, key_time++, code, WL_KEYBOARD_KEY_STATE_RELEASED);
    if (mask != 0) zwp_virtual_keyboard_v1_modifiers(vkbd, 0, 0, 0, 0);
}

void singularity_typing_press_layout(uint32_t cp) {
    LayoutKey *key = layout_key(cp);
    if (vkbd != NULL && key != NULL) press(key->code, key->mask);
}

void singularity_typing_press_code(unsigned int code) {
    if (vkbd != NULL) press(code, 0);
}

void singularity_typing_flush(void) {
    if (wl_disp != NULL) wl_display_flush(wl_disp);
}
