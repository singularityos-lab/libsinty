#define _GNU_SOURCE
#include "engine.h"

/* The engine finds these functions by name when a page uses a security key. */
#define WEB_EXPORT __attribute__((visibility("default"), used))

typedef void (*web_cancelled)(void *);
typedef void (*web_pin_done)(void *, const char *);
typedef void (*web_choice_done)(void *, int);

typedef struct {
    uintptr_t done;
    void *data;
} web_answer;

WEB_EXPORT void fotone_authenticator_begin(void *view, const char *site, int registration, web_cancelled cancel, void *data);
WEB_EXPORT void fotone_authenticator_update(void *view, int status);
WEB_EXPORT void fotone_authenticator_end(void *view, int status);
WEB_EXPORT void fotone_authenticator_pin(void *view, uint64_t retries, int fresh, uint64_t minimum, web_pin_done done, void *data);
WEB_EXPORT void fotone_authenticator_select(void *view, char **names, size_t count, web_choice_done done, void *data);

static web_answer *keep(uintptr_t done, void *data) {
    web_answer *answer = web.g_malloc(sizeof *answer);
    answer->done = done;
    answer->data = data;
    return answer;
}

void fotone_authenticator_begin(void *view, const char *site, int registration, web_cancelled cancel, void *data) {
    web_detail detail = { .text = { NULL } };
    web_page *page = web_page_of(view);
    if (page == NULL) return;
    web_answer *answer = keep((uintptr_t) cancel, data);
    detail.text[0] = site;
    detail.number[0] = registration;
    detail.object[0] = answer;
    if (web_emit(page, WEB_EVENT_KEY_BEGIN, &detail) == 0) web.g_free(answer);
}

void fotone_authenticator_update(void *view, int status) {
    web_detail detail = { .text = { NULL } };
    web_page *page = web_page_of(view);
    if (page == NULL) return;
    detail.number[0] = status;
    web_emit(page, WEB_EVENT_KEY_UPDATE, &detail);
}

void fotone_authenticator_end(void *view, int status) {
    web_page *page = web_page_of(view);
    (void) status;
    if (page != NULL) web_emit(page, WEB_EVENT_KEY_END, NULL);
}

void fotone_authenticator_pin(void *view, uint64_t retries, int fresh, uint64_t minimum, web_pin_done done, void *data) {
    web_detail detail = { .text = { NULL } };
    web_page *page = web_page_of(view);
    if (page != NULL) {
        web_answer *answer = keep((uintptr_t) done, data);
        detail.number[0] = (double) retries;
        detail.number[1] = fresh;
        detail.number[2] = (double) minimum;
        detail.object[0] = answer;
        if (web_emit(page, WEB_EVENT_KEY_PIN, &detail) != 0) return;
        web.g_free(answer);
    }
    done(data, NULL);
}

void fotone_authenticator_select(void *view, char **names, size_t count, web_choice_done done, void *data) {
    web_detail detail = { .text = { NULL } };
    web_page *page = web_page_of(view);
    if (page != NULL) {
        web_answer *answer = keep((uintptr_t) done, data);
        void *joined = web.g_string_new(NULL);
        for (size_t i = 0; i < count; i++) {
            if (i > 0) web.g_string_append_len(joined, "\x1f", 1);
            web.g_string_append_len(joined, names[i], -1);
        }
        char *text = web.g_string_free(joined, 0);
        detail.text[0] = text;
        detail.object[0] = answer;
        int64_t handled = web_emit(page, WEB_EVENT_KEY_SELECT, &detail);
        web.g_free(text);
        if (handled != 0) return;
        web.g_free(answer);
    }
    done(data, -1);
}

void sinty_web_key_cancel(uint64_t handle, int32_t cancelled) {
    web_answer *answer = (void *) (uintptr_t) handle;
    web_cancelled cancel = (web_cancelled) answer->done;
    void *data = answer->data;
    web.g_free(answer);
    if (cancelled) cancel(data);
}

void sinty_web_key_pin(uint64_t handle, const char *pin) {
    web_answer *answer = (void *) (uintptr_t) handle;
    ((web_pin_done) answer->done)(answer->data, pin);
    web.g_free(answer);
}

void sinty_web_key_select(uint64_t handle, int32_t index) {
    web_answer *answer = (void *) (uintptr_t) handle;
    ((web_choice_done) answer->done)(answer->data, index);
    web.g_free(answer);
}
