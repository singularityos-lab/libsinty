#ifndef SINTY_WEB_ENGINE_H
#define SINTY_WEB_ENGINE_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t domain;
    int code;
    char *message;
} web_error;

typedef struct web_list {
    void *data;
    struct web_list *next;
    struct web_list *prev;
} web_list;

typedef struct {
    size_t type;
    uint64_t data[2];
} web_value;

typedef struct {
    size_t type;
    const char *name;
    unsigned class_size;
    unsigned instance_size;
} web_type_query;

typedef struct {
    void **items;
    unsigned length;
} web_array;

typedef struct {
    int fd;
    unsigned short events;
    unsigned short revents;
} web_poll_fd;

typedef struct {
    int x;
    int y;
    int width;
    int height;
} web_rect;

typedef void (*web_callback)(void);
typedef void (*web_ready)(void *, void *, void *);
typedef void (*web_destroy)(void *);
typedef int (*web_source)(void *);

#include "table.h"

struct web_table {
#define WEB_FN(ret, name, args) ret (*name) args;
    WEB_TABLE
#undef WEB_FN
};

extern struct web_table web;

int web_load(void);
int web_ready_state(void);
const char *web_failure(void);

enum {
    WEB_EVENT_LOAD = 1,
    WEB_EVENT_NOTIFY,
    WEB_EVENT_LOAD_FAILED,
    WEB_EVENT_TLS_FAILED,
    WEB_EVENT_TERMINATED,
    WEB_EVENT_POLICY,
    WEB_EVENT_CREATE,
    WEB_EVENT_PERMISSION,
    WEB_EVENT_FULLSCREEN,
    WEB_EVENT_CONTEXT_MENU,
    WEB_EVENT_CLOSE,
    WEB_EVENT_MOUSE_TARGET,
    WEB_EVENT_HISTORY,
    WEB_EVENT_MESSAGE,
    WEB_EVENT_MESSAGE_REPLY,
    WEB_EVENT_EVALUATED,
    WEB_EVENT_SNAPSHOT,
    WEB_EVENT_RESOURCE,
    WEB_EVENT_FILTER,
    WEB_EVENT_ICONS,
    WEB_EVENT_FIND,
    WEB_EVENT_FRAME,
    WEB_EVENT_CURSOR,
    WEB_EVENT_DIALOG,
    WEB_EVENT_AUTHENTICATE,
    WEB_EVENT_FILES,
    WEB_EVENT_OPTIONS,
    WEB_EVENT_NOTIFICATION,
    WEB_EVENT_NOTIFICATION_CLOSED,
    WEB_EVENT_DOWNLOAD,
    WEB_EVENT_DOWNLOAD_DESTINATION,
    WEB_EVENT_DOWNLOAD_CREATED,
    WEB_EVENT_DOWNLOAD_PROGRESS,
    WEB_EVENT_DOWNLOAD_FINISHED,
    WEB_EVENT_DOWNLOAD_FAILED,
    WEB_EVENT_ORIGINS,
    WEB_EVENT_AUTOMATION,
    WEB_EVENT_AUTOMATION_VIEW,
    WEB_EVENT_INPUT_FOCUS,
    WEB_EVENT_INPUT_AREA,
    WEB_EVENT_INPUT_SURROUNDING,
    WEB_EVENT_INPUT_RESET,
    WEB_EVENT_WINDOW_FULLSCREEN,
    WEB_EVENT_ACCESSIBLE,
    WEB_EVENT_SCHEME,
    WEB_EVENT_SUBMIT,
    WEB_EVENT_KEY_BEGIN,
    WEB_EVENT_KEY_UPDATE,
    WEB_EVENT_KEY_END,
    WEB_EVENT_KEY_PIN,
    WEB_EVENT_KEY_SELECT,
};

typedef struct {
    const char *text[4];
    double number[10];
    void *object[4];
} web_detail;

typedef int64_t (*web_handler)(uint64_t owner, int32_t kind, uint64_t detail);

int64_t web_emit(void *owner, int kind, const web_detail *detail);
void *web_display(void);
unsigned long web_listen(void *object, const char *signal, web_callback callback, void *data);
#define web_connect(object, signal, callback, data) web_listen(object, signal, (web_callback) (callback), data)

typedef struct web_page {
    void *view;
    void *target;
    void *toplevel;
    void *frame;
    uint32_t *pixels;
    size_t capacity;
    void *input;
    void *session_state;
    void *certificate;
    int frozen;
    struct web_page *next;
} web_page;

web_page *web_page_of(void *view);
void *web_input_create(void *display, void *view, void *data);
int web_is(void *object, size_t type);
void web_navigation_detail(web_detail *detail, void *action);

#endif
