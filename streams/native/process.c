#define _GNU_SOURCE
#include "stream.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

enum {
    STDIN_PIPE = 1,
    STDIN_INHERIT = 2,
    STDOUT_PIPE = 4,
    STDOUT_SILENCE = 8,
    STDERR_PIPE = 16,
    STDERR_SILENCE = 32,
    STDERR_MERGE = 64,
    INHERIT_FDS = 128,
};

typedef struct {
    atomic_int owners;
    pthread_mutex_t lock;
    pid_t pid;
    int status;
    int ended;
    int event;
    uint64_t input;
    uint64_t output;
    uint64_t error;
} process;

typedef struct {
    int epoll;
    uint64_t owner;
    uint64_t input;
    uint64_t sources[2];
    int open;
    uint8_t *data;
    size_t length;
    size_t sent;
    struct {
        uint8_t *data;
        size_t length;
        size_t room;
    } kept[2];
    int bad;
} gather;

uint64_t sinty_streams_retain(uint64_t handle);
void sinty_streams_release(uint64_t handle);
int64_t sinty_streams_read(uint64_t handle, uint8_t *target, uint64_t count);
int64_t sinty_streams_write(uint64_t handle, const uint8_t *data, uint64_t count);
int64_t sinty_streams_close(uint64_t handle, int32_t input, int32_t output);
int32_t sinty_streams_descriptor(uint64_t handle, int32_t output);

typedef struct {
    char **items;
    size_t count;
    size_t room;
} words;

static words *words_of(uint64_t handle) { return (words *)(uintptr_t)handle; }

static void push_word(words *list, char *item) {
    if (item != NULL && list->count + 1 >= list->room) {
        size_t room = list->room > 0 ? list->room * 2 : 16;
        char **grown = realloc(list->items, room * sizeof *grown);
        if (grown == NULL) {
            free(item);
            return;
        }
        list->items = grown;
        list->room = room;
    }
    if (item != NULL) {
        list->items[list->count++] = item;
        list->items[list->count] = NULL;
    }
}

uint64_t sinty_streams_words_new(int32_t environment) {
    words *made = calloc(1, sizeof *made);
    for (char **each = environ; made != NULL && environment && each != NULL && *each != NULL; ++each) {
        push_word(made, strdup(*each));
    }
    return (uint64_t)(uintptr_t)made;
}

void sinty_streams_words_free(uint64_t handle) {
    words *list = words_of(handle);
    for (size_t i = 0; list != NULL && i < list->count; ++i) {
        free(list->items[i]);
    }
    if (list != NULL) {
        free(list->items);
        free(list);
    }
}

void sinty_streams_words_add(uint64_t handle, const fdn_string *item) { push_word(words_of(handle), sinty_streams_text(item)); }

static char **variable(const words *list, const char *name) {
    size_t length = strlen(name);
    for (size_t i = 0; i < list->count; ++i) {
        if (strncmp(list->items[i], name, length) == 0 && list->items[i][length] == '=') {
            return &list->items[i];
        }
    }
    return NULL;
}

void sinty_streams_words_set(uint64_t handle, const fdn_string *name, const fdn_string *value, int32_t overwrite) {
    char *key = sinty_streams_text(name);
    char *text = sinty_streams_text(value);
    char *made = NULL;
    if (key != NULL && text != NULL && asprintf(&made, "%s=%s", key, text) >= 0) {
        char **place = variable(words_of(handle), key);
        if (place == NULL) {
            push_word(words_of(handle), made);
        } else if (overwrite) {
            free(*place);
            *place = made;
        } else {
            free(made);
        }
    }
    free(key);
    free(text);
}

void sinty_streams_words_unset(uint64_t handle, const fdn_string *name) {
    words *list = words_of(handle);
    char *key = sinty_streams_text(name);
    char **place = key != NULL ? variable(list, key) : NULL;
    if (place != NULL) {
        free(*place);
        memmove(place, place + 1, (size_t)(list->items + list->count - place) * sizeof *place);
        --list->count;
    }
    free(key);
}

static process *process_of(uint64_t handle) { return (process *)(uintptr_t)handle; }

uint64_t sinty_process_retain(uint64_t handle) {
    if (handle != 0) {
        atomic_fetch_add(&process_of(handle)->owners, 1);
    }
    return handle;
}

void sinty_process_release(uint64_t handle) {
    process *held = process_of(handle);
    if (held == NULL || atomic_fetch_sub(&held->owners, 1) != 1) {
        return;
    }
    sinty_streams_release(held->input);
    sinty_streams_release(held->output);
    sinty_streams_release(held->error);
    close(held->event);
    pthread_mutex_destroy(&held->lock);
    free(held);
}

static void *reap(void *data) {
    process *held = data;
    siginfo_t about;
    int status = 0;
    while (waitid(P_PID, (id_t)held->pid, &about, WEXITED | WNOWAIT) < 0 && errno == EINTR) {
    }
    pthread_mutex_lock(&held->lock);
    while (waitpid(held->pid, &status, 0) < 0 && errno == EINTR) {
    }
    held->status = status;
    held->ended = 1;
    pthread_mutex_unlock(&held->lock);
    uint64_t one = 1;
    ssize_t written = write(held->event, &one, sizeof one);
    (void)written;
    sinty_process_release((uint64_t)(uintptr_t)held);
    return NULL;
}

static void close_pair(const int *pair) {
    if (pair[0] >= 0) {
        close(pair[0]);
    }
    if (pair[1] >= 0) {
        close(pair[1]);
    }
}

static void put(int from, int to) {
    if (from == to) {
        fcntl(to, F_SETFD, 0);
    } else {
        dup2(from, to);
    }
}

static _Noreturn void become(char **arguments, char **environment, const char *folder, const char *target, int32_t flags,
                             int32_t death, int32_t session, int32_t nice_by, const int32_t *given, uint64_t given_count,
                             const int *in, const int *out, const int *err, int report) {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    signal(SIGPIPE, SIG_DFL);
    int bad = 0;
    int silent = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (in[0] >= 0) {
        put(in[0], 0);
    } else if ((flags & STDIN_INHERIT) == 0) {
        put(silent, 0);
    }
    if (target != NULL) {
        int fd = open(target, O_WRONLY | O_CREAT | O_CLOEXEC, 0666);
        if (fd < 0) {
            bad = errno;
        } else {
            put(fd, 1);
        }
    } else if (out[1] >= 0) {
        put(out[1], 1);
    } else if ((flags & STDOUT_SILENCE) != 0) {
        put(silent, 1);
    }
    if (err[1] >= 0) {
        put(err[1], 2);
    } else if ((flags & STDERR_SILENCE) != 0) {
        put(silent, 2);
    } else if ((flags & STDERR_MERGE) != 0) {
        put(1, 2);
    }
    for (uint64_t i = 0; i + 1 < given_count; i += 2) {
        put(given[i], given[i + 1]);
    }
    if (bad == 0 && folder != NULL && chdir(folder) != 0) {
        bad = errno;
    }
    if (session) {
        setsid();
    }
    if (death != 0) {
        prctl(PR_SET_PDEATHSIG, death, 0, 0, 0);
    }
    if (nice_by != 0) {
        int lowered = nice(nice_by);
        (void)lowered;
    }
    if (bad == 0) {
        execvpe(arguments[0], arguments, environment);
        bad = errno;
    }
    ssize_t written = write(report, &bad, sizeof bad);
    (void)written;
    _exit(127);
}

uint64_t sinty_process_start(uint64_t arguments, uint64_t variables, const fdn_string *folder, const fdn_string *target,
                             int32_t flags, int32_t death, int32_t session, int32_t nice_by, const int32_t *given,
                             uint64_t given_count, int32_t *code) {
    static char *nothing[] = {NULL};
    const words *line = words_of(arguments);
    char **names = variables != 0 ? words_of(variables)->items : environ;
    int in[2] = {-1, -1};
    int out[2] = {-1, -1};
    int err[2] = {-1, -1};
    int report[2] = {-1, -1};
    *code = 0;
    process *made = calloc(1, sizeof *made);
    char *place = folder->length > 0 ? sinty_streams_text(folder) : NULL;
    char *file = target->length > 0 ? sinty_streams_text(target) : NULL;
    if (made == NULL || line == NULL || line->count == 0) {
        *code = line == NULL || line->count == 0 ? EINVAL : ENOMEM;
    }
    if (*code == 0 && (((flags & STDIN_PIPE) != 0 && pipe2(in, O_CLOEXEC) != 0) ||
                       ((flags & STDOUT_PIPE) != 0 && pipe2(out, O_CLOEXEC) != 0) ||
                       ((flags & STDERR_PIPE) != 0 && pipe2(err, O_CLOEXEC) != 0) || pipe2(report, O_CLOEXEC) != 0)) {
        *code = errno;
    }
    pid_t pid = -1;
    if (*code == 0) {
        sigset_t all;
        sigset_t before;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &before);
        pid = fork();
        if (pid == 0) {
            become(line->items, names != NULL ? names : nothing, place, file, flags, death, session, nice_by, given, given_count, in, out, err, report[1]);
        }
        if (pid < 0) {
            *code = errno;
        }
        pthread_sigmask(SIG_SETMASK, &before, NULL);
    }
    free(place);
    free(file);
    if (pid > 0) {
        close(report[1]);
        report[1] = -1;
        int bad = 0;
        ssize_t got;
        while ((got = read(report[0], &bad, sizeof bad)) < 0 && errno == EINTR) {
        }
        if (got == (ssize_t)sizeof bad) {
            *code = bad;
            while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {
            }
        }
    }
    close_pair(report);
    if (*code != 0) {
        close_pair(in);
        close_pair(out);
        close_pair(err);
        free(made);
        return 0;
    }
    if (in[0] >= 0) {
        close(in[0]);
        made->input = sinty_streams_adopt(-1, in[1], 0);
    }
    if (out[1] >= 0) {
        close(out[1]);
        made->output = sinty_streams_adopt(out[0], -1, 0);
    }
    if (err[1] >= 0) {
        close(err[1]);
        made->error = sinty_streams_adopt(err[0], -1, 0);
    }
    pthread_mutex_init(&made->lock, NULL);
    made->pid = pid;
    made->event = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    atomic_init(&made->owners, 2);
    pthread_t thread;
    pthread_attr_t shape;
    pthread_attr_init(&shape);
    pthread_attr_setdetachstate(&shape, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&shape, 128 * 1024);
    sigset_t all;
    sigset_t before;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    if (pthread_create(&thread, &shape, reap, made) != 0) {
        reap(made);
    }
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    pthread_attr_destroy(&shape);
    return (uint64_t)(uintptr_t)made;
}

int32_t sinty_process_descriptor(uint64_t handle) { return process_of(handle)->event; }

int32_t sinty_process_pid(uint64_t handle) {
    process *held = process_of(handle);
    pthread_mutex_lock(&held->lock);
    int32_t pid = held->ended ? 0 : held->pid;
    pthread_mutex_unlock(&held->lock);
    return pid;
}

int32_t sinty_process_ended(uint64_t handle, int32_t *status) {
    process *held = process_of(handle);
    pthread_mutex_lock(&held->lock);
    int32_t ended = held->ended;
    *status = held->status;
    pthread_mutex_unlock(&held->lock);
    return ended;
}

void sinty_process_signal(uint64_t handle, int32_t number) {
    process *held = process_of(handle);
    pthread_mutex_lock(&held->lock);
    if (!held->ended) {
        kill(held->pid, number);
    }
    pthread_mutex_unlock(&held->lock);
}

uint64_t sinty_process_pipe(uint64_t handle, int32_t which) {
    const process *held = process_of(handle);
    uint64_t found = which == 0 ? held->input : which == 1 ? held->output : held->error;
    return sinty_streams_retain(found);
}

static gather *gather_of(uint64_t handle) { return (gather *)(uintptr_t)handle; }

static void watch(gather *g, int fd, uint32_t events, uint32_t which) {
    struct epoll_event about = {.events = events, .data.u32 = which};
    if (epoll_ctl(g->epoll, EPOLL_CTL_ADD, fd, &about) != 0) {
        g->bad = errno;
    } else {
        ++g->open;
    }
}

uint64_t sinty_gather_new(uint64_t handle, const uint8_t *data, uint64_t length) {
    const process *held = process_of(handle);
    gather *g = calloc(1, sizeof *g);
    if (g == NULL) {
        return 0;
    }
    g->epoll = epoll_create1(EPOLL_CLOEXEC);
    g->owner = sinty_process_retain(handle);
    g->sources[0] = sinty_streams_retain(held->output);
    g->sources[1] = sinty_streams_retain(held->error);
    g->input = sinty_streams_retain(held->input);
    if (length > 0) {
        g->data = malloc((size_t)length);
        if (g->data != NULL) {
            memcpy(g->data, data, (size_t)length);
            g->length = (size_t)length;
        }
    }
    if (g->input != 0) {
        if (g->length > 0) {
            watch(g, sinty_streams_descriptor(g->input, 1), EPOLLOUT, 2);
        } else {
            sinty_streams_close(g->input, 1, 1);
        }
    }
    for (uint32_t i = 0; i < 2; ++i) {
        if (g->sources[i] != 0) {
            watch(g, sinty_streams_descriptor(g->sources[i], 0), EPOLLIN, i);
        }
    }
    watch(g, held->event, EPOLLIN, 3);
    return (uint64_t)(uintptr_t)g;
}

void sinty_gather_free(uint64_t handle) {
    gather *g = gather_of(handle);
    if (g == NULL) {
        return;
    }
    close(g->epoll);
    sinty_process_release(g->owner);
    sinty_streams_release(g->input);
    sinty_streams_release(g->sources[0]);
    sinty_streams_release(g->sources[1]);
    free(g->data);
    free(g->kept[0].data);
    free(g->kept[1].data);
    free(g);
}

int32_t sinty_gather_descriptor(uint64_t handle) { return gather_of(handle)->epoll; }

static void done_with(gather *g, uint64_t source, int output) {
    epoll_ctl(g->epoll, EPOLL_CTL_DEL, sinty_streams_descriptor(source, output), NULL);
    sinty_streams_close(source, 1, 1);
    --g->open;
}

static void draw(gather *g, uint32_t which) {
    for (;;) {
        if (g->kept[which].room - g->kept[which].length < 65536) {
            size_t room = g->kept[which].room * 2 + 65536;
            uint8_t *grown = realloc(g->kept[which].data, room);
            if (grown == NULL) {
                g->bad = ENOMEM;
                return;
            }
            g->kept[which].data = grown;
            g->kept[which].room = room;
        }
        int64_t got = sinty_streams_read(g->sources[which], g->kept[which].data + g->kept[which].length, 65536);
        if (got > 0) {
            g->kept[which].length += (size_t)got;
            continue;
        }
        if (got == 0 || got == SINTY_FAILED) {
            done_with(g, g->sources[which], 0);
        }
        return;
    }
}

int32_t sinty_gather_step(uint64_t handle) {
    gather *g = gather_of(handle);
    struct epoll_event about[4];
    int count = epoll_wait(g->epoll, about, 4, 0);
    for (int i = 0; i < count; ++i) {
        uint32_t which = about[i].data.u32;
        if (which < 2) {
            draw(g, which);
        } else if (which == 2) {
            int64_t sent = sinty_streams_write(g->input, g->data + g->sent, g->length - g->sent);
            if (sent > 0) {
                g->sent += (size_t)sent;
            }
            if (sent == SINTY_FAILED || g->sent == g->length) {
                done_with(g, g->input, 1);
            }
        } else {
            epoll_ctl(g->epoll, EPOLL_CTL_DEL, process_of(g->owner)->event, NULL);
            --g->open;
        }
    }
    return g->open;
}

uint64_t sinty_gather_size(uint64_t handle, int32_t which) { return gather_of(handle)->kept[which].length; }

void sinty_gather_copy(uint64_t handle, int32_t which, uint8_t *target) {
    const gather *g = gather_of(handle);
    if (g->kept[which].length > 0) {
        memcpy(target, g->kept[which].data, g->kept[which].length);
    }
}
