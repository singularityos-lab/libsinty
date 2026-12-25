#define _GNU_SOURCE
#include "engine.h"

#include <dlfcn.h>
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/timerfd.h>
#include <unistd.h>

struct web_table web;

static int tried;
static int ready;
static char failure[256];
static web_handler handler;
static void *display;

static void fail(const char *text) {
    if (text == NULL) text = "";
    strncpy(failure, text, sizeof failure - 1);
}

int web_load(void) {
    static const char *names[] = {"libfotone.so.0", "/usr/local/lib/libfotone.so.0", "/usr/lib/libfotone.so.0", NULL};
    void *library = NULL;
    if (tried) return ready;
    tried = 1;
    for (int i = 0; names[i] != NULL && library == NULL; i++) library = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL);
    if (library == NULL) {
        fail(dlerror());
        return 0;
    }
#define WEB_FN(ret, name, args)                              \
    web.name = (ret (*) args) (uintptr_t) dlsym(library, #name);         \
    if (web.name == NULL) {                                  \
        fail(#name);                                         \
        return 0;                                            \
    }
    WEB_TABLE
#undef WEB_FN
    ready = 1;
    return 1;
}

int web_ready_state(void) {
    return ready;
}

const char *web_failure(void) {
    return failure;
}

const char *sinty_web_failure(void) {
    return failure;
}

int32_t sinty_web_start(web_handler callback) {
    if (!web_load()) return 0;
    handler = callback;
    return 1;
}

int64_t web_emit(void *owner, int kind, const web_detail *detail) {
    static const web_detail empty;
    if (handler == NULL) return 0;
    return handler((uint64_t) (uintptr_t) owner, kind, (uint64_t) (uintptr_t) (detail != NULL ? detail : &empty));
}

const char *sinty_web_text(uint64_t detail, int32_t index) {
    const web_detail *found = (const web_detail *) (uintptr_t) detail;
    return found->text[index];
}

double sinty_web_number(uint64_t detail, int32_t index) {
    const web_detail *found = (const web_detail *) (uintptr_t) detail;
    return found->number[index];
}

uint64_t sinty_web_object(uint64_t detail, int32_t index) {
    const web_detail *found = (const web_detail *) (uintptr_t) detail;
    return (uint64_t) (uintptr_t) found->object[index];
}

void sinty_web_free(char *text) {
    if (ready) web.g_free(text);
}

void sinty_web_unref(uint64_t object) {
    if (object != 0 && ready) web.g_object_unref((void *) (uintptr_t) object);
}

void sinty_web_ref(uint64_t object) {
    if (object != 0 && ready) web.g_object_ref((void *) (uintptr_t) object);
}

unsigned long web_listen(void *object, const char *signal, web_callback callback, void *data) {
    return web.g_signal_connect_data(object, signal, callback, data, NULL, 0);
}

int web_is(void *object, size_t type) {
    return object != NULL && web.g_type_check_instance_is_a(object, type);
}

static int loop_fd = -1;
static int timer_fd = -1;
static struct {
    int fd;
    unsigned events;
} watched[256];
static int watched_count;

static int find_watch(int fd) {
    for (int i = 0; i < watched_count; i++)
        if (watched[i].fd == fd) return i;
    return -1;
}

static void follow(web_poll_fd *fds, int count) {
    struct {
        int fd;
        unsigned events;
    } wanted[256];
    int total = 0;
    for (int i = 0; i < count; i++) {
        int at = 0;
        while (at < total && wanted[at].fd != fds[i].fd) at++;
        if (at == total) {
            if (total == 256) break;
            wanted[total].fd = fds[i].fd;
            wanted[total].events = 0;
            total++;
        }
        wanted[at].events |= fds[i].events;
    }
    for (int i = 0; i < watched_count; i++) {
        int at = 0;
        while (at < total && wanted[at].fd != watched[i].fd) at++;
        if (at == total) epoll_ctl(loop_fd, EPOLL_CTL_DEL, watched[i].fd, NULL);
    }
    int kept = 0;
    for (int i = 0; i < total; i++) {
        struct epoll_event event = {0};
        event.events = ((wanted[i].events & POLLIN) ? EPOLLIN : 0) | ((wanted[i].events & POLLOUT) ? EPOLLOUT : 0) |
                       ((wanted[i].events & POLLPRI) ? EPOLLPRI : 0);
        event.data.fd = wanted[i].fd;
        int old = find_watch(wanted[i].fd);
        int same = old >= 0 && watched[old].events == wanted[i].events;
        if (!same || epoll_ctl(loop_fd, EPOLL_CTL_MOD, wanted[i].fd, &event) != 0) {
            if (epoll_ctl(loop_fd, EPOLL_CTL_ADD, wanted[i].fd, &event) != 0 && errno == EEXIST)
                epoll_ctl(loop_fd, EPOLL_CTL_MOD, wanted[i].fd, &event);
        }
    }
    for (int i = 0; i < total; i++) {
        watched[kept].fd = wanted[i].fd;
        watched[kept].events = wanted[i].events;
        kept++;
    }
    watched_count = kept;
}

static void rearm(void) {
    void *context = web.g_main_context_default();
    web_poll_fd fds[256];
    int priority = 0;
    int timeout = -1;
    if (!web.g_main_context_acquire(context)) return;
    if (web.g_main_context_prepare(context, &priority)) timeout = 0;
    int next = -1;
    int count = web.g_main_context_query(context, priority > 1000 ? priority : 1000, &next, fds, 256);
    if (count > 256) count = 256;
    if (timeout != 0) timeout = next;
    follow(fds, count);
    web.g_main_context_release(context);
    struct itimerspec when = {0};
    if (timeout == 0) when.it_value.tv_nsec = 1;
    if (timeout > 0) {
        when.it_value.tv_sec = timeout / 1000;
        when.it_value.tv_nsec = (long) (timeout % 1000) * 1000000;
    }
    timerfd_settime(timer_fd, 0, &when, NULL);
}

static int pumping;

int32_t sinty_web_loop_fd(void) {
    if (!ready) return -1;
    if (loop_fd >= 0) return loop_fd;
    loop_fd = epoll_create1(EPOLL_CLOEXEC);
    timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    struct epoll_event event = {0};
    event.events = EPOLLIN;
    event.data.fd = timer_fd;
    epoll_ctl(loop_fd, EPOLL_CTL_ADD, timer_fd, &event);
    rearm();
    return loop_fd;
}

void sinty_web_pump(void) {
    uint64_t expired;
    if (loop_fd < 0 || pumping) return;
    pumping = 1;
    if (read(timer_fd, &expired, sizeof expired) < 0) expired = 0;
    int64_t limit = web.g_get_monotonic_time() + 8000;
    while (web.g_main_context_iteration(NULL, 0) && web.g_get_monotonic_time() < limit) {
    }
    rearm();
    pumping = 0;
}

void *web_display(void) {
    static const uint32_t formats[] = {0x34325241, 0x34325258, 0};
    web_error *error = NULL;
    if (display != NULL || !web_load()) return display;
    display = web.fotone_display_new(NULL);
    for (int i = 0; formats[i] != 0; i++) web.fotone_display_add_format(display, formats[i], 0);
    web.fotone_display_set_input_method_func(display, (web_callback) web_input_create, NULL);
    if (!web.wpe_display_connect(display, &error) && error != NULL) {
        fail(error->message);
        web.g_error_free(error);
    }
    web.wpe_settings_set_boolean(web.wpe_display_get_settings(display), "/wpe-platform/create-views-with-a-toplevel", 0, 0, NULL);
    return display;
}

void sinty_web_display_boolean(const char *key, int32_t value) {
    if (web_display() != NULL) web.wpe_settings_set_boolean(web.wpe_display_get_settings(display), key, value, 0, NULL);
}

void sinty_web_display_text(const char *key, const char *value) {
    if (web_display() != NULL) web.wpe_settings_set_string(web.wpe_display_get_settings(display), key, value, 0, NULL);
}

void sinty_web_display_byte(const char *key, int32_t value) {
    if (web_display() != NULL) web.wpe_settings_set_byte(web.wpe_display_get_settings(display), key, (uint8_t) value, 0, NULL);
}

void sinty_web_display_double(const char *key, double value) {
    if (web_display() != NULL) web.wpe_settings_set_double(web.wpe_display_get_settings(display), key, value, 0, NULL);
}

void sinty_web_display_uint(const char *key, uint32_t value) {
    if (web_display() != NULL) web.wpe_settings_set_uint32(web.wpe_display_get_settings(display), key, value, 0, NULL);
}

void sinty_web_display_screen(int32_t width, int32_t height, double scale, const char *connector, int32_t refresh) {
    if (web_display() == NULL) return;
    web.fotone_display_set_screen(display, width, height, scale);
    web.fotone_display_set_output(display, connector, refresh);
}

uint8_t *sinty_web_alloc(uint64_t size) {
    return malloc(size + 1);
}

void sinty_web_release(uint8_t *memory) {
    free(memory);
}

char *sinty_web_site(const char *host) {
    if (!ready) return NULL;
    const char *site = web.soup_tld_get_base_domain(host, NULL);
    return web.g_strdup(site != NULL ? site : host);
}

int64_t sinty_web_now(void) {
    return ready ? web.g_get_monotonic_time() : 0;
}

int32_t sinty_web_process(void) {
    return (int32_t) getpid();
}
