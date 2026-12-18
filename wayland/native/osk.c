#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>

#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include <stdio.h>
#include "connection.h"

#include "virtual-keyboard-unstable-v1-client-protocol.h"
#include "osk.h"

static struct zwp_virtual_keyboard_manager_v1 *manager = NULL;
static struct zwp_virtual_keyboard_v1 *keyboard = NULL;
static struct wl_display *display = NULL;
static struct xkb_context *context = NULL;
static struct xkb_keymap *keymap = NULL;
static struct xkb_state *label_state = NULL;
static uint32_t key_time = 0;

static void registry_global(void *data, struct wl_registry *registry, uint32_t name,
                            const char *iface, uint32_t version) {
    (void) data; (void) version;
    if (strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name) == 0) {
        manager = wl_registry_bind(registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
    }
}

static void registry_remove(void *data, struct wl_registry *registry, uint32_t name) {
    (void) data; (void) registry; (void) name;
}

static const struct wl_registry_listener registry_listener = { registry_global, registry_remove };

static int ensure_keyboard(void) {
    if (keyboard != NULL) return 1;
    display = sinty_wayland_display();
    if (display == NULL) return 0;
    if (display == NULL) return 0;
    if (manager == NULL) {
        struct wl_registry *registry = wl_display_get_registry(display);
        wl_registry_add_listener(registry, &registry_listener, NULL);
        wl_display_roundtrip(display);
        wl_registry_destroy(registry);
    }
    if (manager == NULL) return 0;
    struct wl_seat *seat = sinty_wayland_seat();
    if (seat == NULL) return 0;
    keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(manager, seat);
    return keyboard != NULL;
}

int singularity_osk_set_layout(const char *layout, const char *variant) {
    if (!ensure_keyboard()) return 0;
    if (context == NULL) context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (context == NULL) return 0;
    struct xkb_rule_names names = {
        .layout = layout,
        .variant = variant,
    };
    struct xkb_keymap *next = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (next == NULL) return 0;
    char *text = xkb_keymap_get_as_string(next, XKB_KEYMAP_FORMAT_TEXT_V1);
    if (text == NULL) {
        xkb_keymap_unref(next);
        return 0;
    }
    size_t size = strlen(text) + 1;
    int fd = memfd_create("singularity-osk-keymap", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, (off_t) size) < 0) {
        if (fd >= 0) close(fd);
        free(text);
        xkb_keymap_unref(next);
        return 0;
    }
    void *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        close(fd);
        free(text);
        xkb_keymap_unref(next);
        return 0;
    }
    memcpy(map, text, size);
    munmap(map, size);
    free(text);
    zwp_virtual_keyboard_v1_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t) size);
    close(fd);
    wl_display_flush(display);

    if (label_state != NULL) xkb_state_unref(label_state);
    if (keymap != NULL) xkb_keymap_unref(keymap);
    keymap = next;
    label_state = xkb_state_new(keymap);
    return 1;
}

static uint32_t modifier_bit(const char *name) {
    if (keymap == NULL) return 0;
    xkb_mod_index_t index = xkb_keymap_mod_get_index(keymap, name);
    return index >= 32 ? 0 : (1u << index);
}

static uint32_t modifier_mask(unsigned int modifiers) {
    uint32_t mask = 0;
    if (modifiers & SINGULARITY_OSK_SHIFT) mask |= modifier_bit(XKB_MOD_NAME_SHIFT);
    if (modifiers & SINGULARITY_OSK_CTRL) mask |= modifier_bit(XKB_MOD_NAME_CTRL);
    if (modifiers & SINGULARITY_OSK_ALT) mask |= modifier_bit(XKB_MOD_NAME_ALT);
    if (modifiers & SINGULARITY_OSK_SUPER) mask |= modifier_bit(XKB_MOD_NAME_LOGO);
    return mask;
}

void singularity_osk_press(unsigned int evdev_code, unsigned int modifiers) {
    if (keyboard == NULL || keymap == NULL) return;
    uint32_t mask = modifier_mask(modifiers);
    zwp_virtual_keyboard_v1_modifiers(keyboard, mask, 0, 0, 0);
    zwp_virtual_keyboard_v1_key(keyboard, key_time++, evdev_code, WL_KEYBOARD_KEY_STATE_PRESSED);
    zwp_virtual_keyboard_v1_key(keyboard, key_time++, evdev_code, WL_KEYBOARD_KEY_STATE_RELEASED);
    zwp_virtual_keyboard_v1_modifiers(keyboard, 0, 0, 0, 0);
    wl_display_flush(display);
}

int singularity_osk_lookup(unsigned int keysym, unsigned int level) {
    if (keyboard == NULL || keymap == NULL) return -1;
    xkb_keycode_t min = xkb_keymap_min_keycode(keymap);
    xkb_keycode_t max = xkb_keymap_max_keycode(keymap);
    for (xkb_keycode_t code = min; code <= max; code++) {
        const xkb_keysym_t *syms = NULL;
        int count = xkb_keymap_key_get_syms_by_level(keymap, code, 0, level, &syms);
        for (int i = 0; i < count; i++) {
            if (syms[i] == keysym && code >= 8) return (int) (code - 8);
        }
    }
    return -1;
}

uint32_t singularity_osk_label(unsigned int evdev_code, int shifted) {
    if (keymap == NULL || label_state == NULL) return 0;
    xkb_state_update_mask(label_state, shifted ? modifier_bit(XKB_MOD_NAME_SHIFT) : 0, 0, 0, 0, 0, 0);
    return xkb_keysym_to_utf32(xkb_state_key_get_one_sym(label_state, evdev_code + 8));
}
