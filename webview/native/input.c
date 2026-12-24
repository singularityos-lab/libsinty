#define _GNU_SOURCE
#include "engine.h"

#include <stdlib.h>
#include <string.h>

#define OBJ(value) ((void *) (uintptr_t) (value))

static uint32_t modifiers_of(uint32_t state) {
    static const uint32_t from[] = {4, 1, 8, 335544320, 2, 256, 512, 1024, 2048, 4096};
    static const uint32_t to[] = {1, 2, 4, 8, 16, 256, 512, 1024, 2048, 4096};
    uint32_t result = 0;
    for (int i = 0; i < 10; i++)
        if (state & from[i]) result |= to[i];
    return result;
}

static void send_event(web_page *page, void *event) {
    web.wpe_view_event(page->target, event);
    web.wpe_event_unref(event);
}

void sinty_web_pointer(uint64_t handle, int32_t kind, int32_t source, uint32_t time, uint32_t state, double x, double y, double dx, double dy) {
    web_page *page = OBJ(handle);
    send_event(page, web.wpe_event_pointer_move_new(kind, page->target, source, time, (int) modifiers_of(state), x, y, dx, dy));
}

void sinty_web_button(uint64_t handle, int32_t pressed, int32_t source, uint32_t time, uint32_t state, uint32_t button, double x, double y) {
    web_page *page = OBJ(handle);
    unsigned presses = pressed ? web.wpe_view_compute_press_count(page->target, x, y, button, time) : 0;
    send_event(page, web.wpe_event_pointer_button_new(pressed ? 1 : 2, page->target, source, time, (int) modifiers_of(state), button, x, y, presses));
}

void sinty_web_scroll(uint64_t handle, int32_t source, uint32_t time, uint32_t state, double dx, double dy, int32_t precise, int32_t stop, double x, double y) {
    web_page *page = OBJ(handle);
    send_event(page, web.wpe_event_scroll_new(page->target, source, time, (int) modifiers_of(state), dx, dy, precise, stop, x, y));
}

void sinty_web_key(uint64_t handle, int32_t pressed, uint32_t time, uint32_t state, uint32_t code, uint32_t value) {
    web_page *page = OBJ(handle);
    send_event(page, web.wpe_event_keyboard_new(pressed ? 7 : 8, page->target, 2, time, (int) modifiers_of(state), code, value));
}

void sinty_web_touch(uint64_t handle, int32_t kind, uint32_t time, uint32_t state, uint32_t sequence, double x, double y) {
    web_page *page = OBJ(handle);
    send_event(page, web.wpe_event_touch_new(kind, page->target, 3, time, (int) modifiers_of(state), sequence, x, y));
}

void sinty_web_focus(uint64_t handle, int32_t focused) {
    web_page *page = OBJ(handle);
    if (focused) web.wpe_view_focus_in(page->target);
    else web.wpe_view_focus_out(page->target);
}

typedef struct {
    char *preedit;
    unsigned caret;
    char *around;
    unsigned cursor;
} composition;

typedef struct {
    void (*get_preedit)(void *, char **, web_list **, unsigned *);
    int (*filter)(void *, void *);
    void (*focus_in)(void *);
    void (*focus_out)(void *);
    void (*set_area)(void *, int, int, int, int);
    void (*set_surrounding)(void *, const char *, unsigned, unsigned, unsigned);
    void (*reset)(void *);
} input_class;

static size_t input_type;

static void free_composition(void *data) {
    composition *state = data;
    web.g_free(state->preedit);
    web.g_free(state->around);
    free(state);
}

static composition *composition_of(void *context) {
    composition *state = web.g_object_get_data(context, "sinty-web-composition");
    if (state != NULL) return state;
    state = calloc(1, sizeof *state);
    web.g_object_set_data_full(context, "sinty-web-composition", state, (web_callback) free_composition);
    return state;
}

static web_page *page_of(void *context) {
    return web_page_of(web.wpe_input_method_context_get_view(context));
}

static void get_preedit(void *context, char **text, web_list **underlines, unsigned *caret) {
    composition *state = composition_of(context);
    const char *value = state->preedit != NULL ? state->preedit : "";
    if (text != NULL) *text = web.g_strdup(value);
    if (underlines != NULL) {
        *underlines = NULL;
        unsigned length = (unsigned) web.g_utf8_strlen(value, -1);
        if (length > 0) *underlines = web.g_list_append(NULL, web.wpe_input_method_underline_new(0, length));
    }
    if (caret != NULL) *caret = state->caret;
}

static int filter(void *context, void *event) {
    (void) context;
    (void) event;
    return 0;
}

static void emit_focus(void *context, int focused) {
    web_detail detail = { .text = { NULL } };
    web_page *page = page_of(context);
    if (page == NULL) return;
    page->input = focused ? context : NULL;
    detail.number[0] = focused;
    detail.number[1] = web.wpe_input_method_context_get_input_purpose(context);
    detail.number[2] = web.wpe_input_method_context_get_input_hints(context);
    web_emit(page, WEB_EVENT_INPUT_FOCUS, &detail);
}

static void focus_in(void *context) {
    emit_focus(context, 1);
}

static void focus_out(void *context) {
    emit_focus(context, 0);
}

static void set_area(void *context, int x, int y, int width, int height) {
    web_detail detail = { .text = { NULL } };
    web_page *page = page_of(context);
    if (page == NULL) return;
    detail.number[0] = x;
    detail.number[1] = y;
    detail.number[2] = width;
    detail.number[3] = height;
    web_emit(page, WEB_EVENT_INPUT_AREA, &detail);
}

static void set_surrounding(void *context, const char *text, unsigned length, unsigned cursor, unsigned selection) {
    web_detail detail = { .text = { NULL } };
    web_page *page = page_of(context);
    if (page == NULL) return;
    char *copy = web.g_strndup(text != NULL ? text : "", text != NULL ? length : 0);
    composition *state = composition_of(context);
    web.g_free(state->around);
    state->around = web.g_strdup(copy);
    state->cursor = cursor;
    detail.text[0] = copy;
    detail.number[0] = cursor;
    detail.number[1] = selection;
    web_emit(page, WEB_EVENT_INPUT_SURROUNDING, &detail);
    web.g_free(copy);
}

static void reset(void *context) {
    web_page *page = page_of(context);
    if (page != NULL) web_emit(page, WEB_EVENT_INPUT_RESET, NULL);
}

static void init_class(void *type_class, void *data) {
    web_type_query base;
    (void) data;
    web.g_type_query(web.g_object_get_type(), &base);
    input_class *methods = (input_class *) ((char *) type_class + base.class_size);
    methods->get_preedit = get_preedit;
    methods->filter = filter;
    methods->focus_in = focus_in;
    methods->focus_out = focus_out;
    methods->set_area = set_area;
    methods->set_surrounding = set_surrounding;
    methods->reset = reset;
}

static void on_purpose(void *context, void *spec, void *data) {
    (void) spec;
    (void) data;
    web_page *page = page_of(context);
    if (page != NULL && page->input == context) emit_focus(context, 1);
}

void *web_input_create(void *display, void *view, void *data) {
    (void) display;
    (void) data;
    if (input_type == 0) {
        web_type_query parent;
        web.g_type_query(web.wpe_input_method_context_get_type(), &parent);
        input_type = web.g_type_register_static_simple(parent.type, "SintyWebInputContext", parent.class_size, (web_callback) init_class,
                                                       parent.instance_size, NULL, 0);
    }
    void *context = web.g_object_new(input_type, "view", view, NULL);
    web_connect(context, "notify::input-purpose", on_purpose, NULL);
    web_connect(context, "notify::input-hints", on_purpose, NULL);
    return context;
}

void sinty_web_input_commit(uint64_t handle, const char *text) {
    void *context = ((web_page *) OBJ(handle))->input;
    if (context != NULL) web.g_signal_emit_by_name(context, "committed", text);
}

static size_t step(const char *text, size_t size, size_t at, int chars) {
    while (chars > 0 && at < size) {
        at++;
        while (at < size && (text[at] & 0xc0) == 0x80) at++;
        chars--;
    }
    while (chars < 0 && at > 0) {
        at--;
        while (at > 0 && (text[at] & 0xc0) == 0x80) at--;
        chars++;
    }
    return at;
}

static int units(const char *text, size_t from, size_t to) {
    int count = 0;
    for (size_t i = from; i < to; i++) {
        unsigned char byte = (unsigned char) text[i];
        if ((byte & 0xc0) != 0x80) count += byte >= 0xf0 ? 2 : 1;
    }
    return count;
}

void sinty_web_input_delete(uint64_t handle, int32_t offset, int32_t count) {
    void *context = ((web_page *) OBJ(handle))->input;
    if (context == NULL) return;
    composition *state = composition_of(context);
    const char *text = state->around != NULL ? state->around : "";
    size_t size = strlen(text);
    size_t cursor = state->cursor > size ? size : state->cursor;
    size_t start = step(text, size, cursor, offset);
    size_t end = step(text, size, start, count);
    int distance = start < cursor ? -units(text, start, cursor) : units(text, cursor, start);
    web.g_signal_emit_by_name(context, "delete-surrounding", distance, (unsigned) units(text, start, end));
}

void sinty_web_input_preedit(uint64_t handle, int32_t stage, const char *text, uint32_t caret) {
    void *context = ((web_page *) OBJ(handle))->input;
    if (context == NULL) return;
    composition *state = composition_of(context);
    char *copy = web.g_strdup(text);
    web.g_free(state->preedit);
    state->preedit = copy;
    state->caret = caret;
    web.g_signal_emit_by_name(context, stage == 0 ? "preedit-started" : stage == 1 ? "preedit-changed" : "preedit-finished");
}
