#define _GNU_SOURCE
#include "engine.h"

#define OBJ(value) ((void *) (uintptr_t) (value))
#define NUM(value) ((uint64_t) (uintptr_t) (value))

uint32_t sinty_web_menu_count(uint64_t menu) {
    return web.webkit_context_menu_get_n_items(OBJ(menu));
}

uint64_t sinty_web_menu_item(uint64_t menu, uint32_t index) {
    return NUM(web.webkit_context_menu_get_item_at_position(OBJ(menu), index));
}

const char *sinty_web_menu_title(uint64_t item) {
    return web.webkit_context_menu_item_get_title(OBJ(item));
}

int32_t sinty_web_menu_stock(uint64_t item) {
    if (web.webkit_context_menu_item_is_separator(OBJ(item))) return -1;
    return web.webkit_context_menu_item_get_stock_action(OBJ(item));
}

uint64_t sinty_web_menu_submenu(uint64_t item) {
    return NUM(web.webkit_context_menu_item_get_submenu(OBJ(item)));
}

uint64_t sinty_web_menu_action(uint64_t item) {
    void *action = web.webkit_context_menu_item_get_gaction(OBJ(item));
    return action != NULL ? NUM(web.g_object_ref(action)) : 0;
}

int32_t sinty_web_menu_enabled(uint64_t action) {
    return web.g_action_get_enabled(OBJ(action));
}

int32_t sinty_web_menu_checked(uint64_t action) {
    void *state = web.g_action_get_state(OBJ(action));
    if (state == NULL) return -1;
    int checked = web.g_variant_is_of_type(state, "b") ? web.g_variant_get_boolean(state) : -1;
    web.g_variant_unref(state);
    return checked;
}

uint64_t sinty_web_menu_target(uint64_t item) {
    void *target = web.webkit_context_menu_item_get_gaction_target(OBJ(item));
    return target != NULL ? NUM(web.g_variant_ref(target)) : 0;
}

void sinty_web_menu_activate(uint64_t action, uint64_t target) {
    web.g_action_activate(OBJ(action), OBJ(target));
}

void sinty_web_menu_release(uint64_t action, uint64_t target) {
    if (action != 0) web.g_object_unref(OBJ(action));
    if (target != 0) web.g_variant_unref(OBJ(target));
}
