#define _GNU_SOURCE
#include "stream.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <zlib.h>

enum { KIND_DESCRIPTOR = 0, KIND_SOCKET = 1, KIND_MEMORY = 2, KIND_INFLATE = 3, KIND_DEFLATE = 4, KIND_BORROWED = 5, KIND_EXPAND = 6 };

typedef struct {
    uint8_t *data;
    size_t start;
    size_t end;
    size_t room;
} run;

typedef struct stream {
    atomic_int owners;
    atomic_int waiting;
    pthread_mutex_t lock;
    int kind;
    int input;
    int output;
    int input_closed;
    int output_closed;
    int code;
    uint32_t timeout;
    int newline;
    run ahead;
    run behind;
    SSL_CTX *context;
    SSL *ssl;
    int server;
    int demand;
    int secure;
    char *host;
    uint64_t certificate;
    uint64_t authority;
    int32_t (*rule)(uint64_t, int32_t, void *);
    void *rule_data;
    void (*rule_destroy)(void *);
    uint64_t base;
    z_stream *zip;
    int zip_ended;
    size_t stolen;
    char *temporary;
    char *final;
    char message[512];
} stream;

typedef struct {
    atomic_int owners;
    X509 *certificate;
    EVP_PKEY *key;
    STACK_OF(X509) *chain;
} identity;

static stream *of(uint64_t handle) { return (stream *)(uintptr_t)handle; }

char *sinty_streams_text(const fdn_string *value) {
    return strndup(value->data != NULL ? value->data : "", value->length);
}

static size_t sequence(const unsigned char *at, size_t left) {
    unsigned char lead = at[0];
    size_t length = 0;
    if (lead < 0x80) {
        length = 1;
    } else if (lead >= 0xC2 && lead < 0xE0) {
        length = 2;
    } else if ((lead & 0xF0) == 0xE0) {
        length = 3;
    } else if (lead >= 0xF0 && lead < 0xF5) {
        length = 4;
    }
    if (length == 0 || length > left) {
        return 0;
    }
    for (size_t i = 1; i < length; ++i) {
        if ((at[i] & 0xC0) != 0x80) {
            return 0;
        }
    }
    if ((lead == 0xE0 && at[1] < 0xA0) || (lead == 0xED && at[1] > 0x9F) || (lead == 0xF0 && at[1] < 0x90) ||
        (lead == 0xF4 && at[1] > 0x8F)) {
        return 0;
    }
    return length;
}

void sinty_streams_give(fdn_string *result, const char *value, size_t length) {
    const unsigned char *source = (const unsigned char *)value;
    size_t bad = 0;
    for (size_t i = 0; i < length;) {
        size_t step = sequence(source + i, length - i);
        bad += step == 0;
        i += step != 0 ? step : 1;
    }
    char *made = NULL;
    if (bad > 0) {
        made = malloc(length + bad * 2 + 1);
        if (made == NULL) {
            return;
        }
        size_t at = 0;
        for (size_t i = 0; i < length;) {
            size_t step = sequence(source + i, length - i);
            if (step != 0) {
                memcpy(made + at, source + i, step);
                at += step;
                i += step;
            } else {
                memcpy(made + at, "\xEF\xBF\xBD", 3);
                at += 3;
                ++i;
            }
        }
        value = made;
        length = at;
    }
    fdn_string plain = fdn_string_static(value, length);
    *result = foundation_runtime_string_copy(&plain);
    free(made);
}

static void fail(stream *s, int code, const char *what) {
    s->code = code;
    snprintf(s->message, sizeof s->message, "%s: %s", what, strerror(code));
}

static void complain(stream *s, int code, const char *message) {
    s->code = code;
    snprintf(s->message, sizeof s->message, "%s", message);
}

static size_t run_size(const run *r) { return r->end - r->start; }

static uint8_t *run_room(run *r, size_t count) {
    if (r->start > 0 && (r->start == r->end || r->end + count > r->room)) {
        memmove(r->data, r->data + r->start, run_size(r));
        r->end -= r->start;
        r->start = 0;
    }
    if (r->end + count > r->room) {
        size_t room = r->room > 0 ? r->room : 4096;
        while (room < r->end + count) {
            room *= 2;
        }
        uint8_t *grown = realloc(r->data, room);
        if (grown == NULL) {
            return NULL;
        }
        r->data = grown;
        r->room = room;
    }
    return r->data + r->end;
}

static size_t run_take(run *r, uint8_t *target, size_t count) {
    size_t size = run_size(r) < count ? run_size(r) : count;
    if (size > 0) {
        if (target != NULL) {
            memcpy(target, r->data + r->start, size);
        }
        r->start += size;
    }
    return size;
}

static stream *blank(int kind) {
    stream *s = calloc(1, sizeof *s);
    if (s == NULL) {
        return NULL;
    }
    atomic_init(&s->owners, 1);
    pthread_mutex_init(&s->lock, NULL);
    s->kind = kind;
    s->input = -1;
    s->output = -1;
    return s;
}

static void open_wide(int fd) {
    int flags = fcntl(fd, F_GETFL);
    if (flags >= 0) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
}

/* A broken peer must give an error, not end the program: TLS and plain descriptors write without MSG_NOSIGNAL. */
static void ignore_broken_pipes(void) {
    struct sigaction now;
    if (sigaction(SIGPIPE, NULL, &now) == 0 && now.sa_handler == SIG_DFL) {
        signal(SIGPIPE, SIG_IGN);
    }
}

static int is_socket(int fd) {
    struct stat found;
    return fd >= 0 && fstat(fd, &found) == 0 && S_ISSOCK(found.st_mode);
}

uint64_t sinty_streams_adopt(int input, int output, int kind) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    if (is_socket(output)) {
        pthread_once(&once, ignore_broken_pipes);
    }
    stream *s = blank(kind);
    if (s == NULL) {
        return 0;
    }
    s->input = input;
    s->output = output;
    s->input_closed = input < 0;
    s->output_closed = output < 0;
    if (kind != KIND_BORROWED) {
        if (input >= 0) {
            open_wide(input);
        }
        if (output >= 0 && output != input) {
            open_wide(output);
        }
    }
    return (uint64_t)(uintptr_t)s;
}

uint64_t sinty_streams_memory(const uint8_t *data, uint64_t length) {
    stream *s = blank(KIND_MEMORY);
    if (s == NULL) {
        return 0;
    }
    if (length > 0) {
        uint8_t *target = run_room(&s->ahead, (size_t)length);
        if (target != NULL) {
            memcpy(target, data, (size_t)length);
            s->ahead.end += (size_t)length;
        }
    }
    return (uint64_t)(uintptr_t)s;
}

uint64_t sinty_streams_retain(uint64_t handle) {
    if (handle != 0) {
        atomic_fetch_add(&of(handle)->owners, 1);
    }
    return handle;
}

static void drop_descriptors(stream *s) {
    if (s->kind == KIND_BORROWED) {
        s->input = s->output = -1;
        return;
    }
    int input = s->input;
    int output = s->output;
    s->input = s->output = -1;
    if (s->kind == KIND_SOCKET && input >= 0 && atomic_load(&s->waiting) > 0) {
        shutdown(input, SHUT_RDWR);
    }
    if (input >= 0) {
        close(input);
    }
    if (output >= 0 && output != input) {
        close(output);
    }
}

static int settle_file(stream *s) {
    if (s->final == NULL) {
        return 0;
    }
    int bad = 0;
    if (s->output >= 0 && fsync(s->output) != 0 && errno != EINVAL) {
        bad = errno;
    }
    if (bad == 0 && rename(s->temporary, s->final) != 0) {
        bad = errno;
    }
    if (bad != 0) {
        unlink(s->temporary);
    }
    free(s->temporary);
    free(s->final);
    s->temporary = s->final = NULL;
    return bad;
}

void sinty_streams_release(uint64_t handle) {
    stream *s = of(handle);
    if (s == NULL || atomic_fetch_sub(&s->owners, 1) != 1) {
        return;
    }
    if (s->ssl != NULL) {
        SSL_free(s->ssl);
    }
    if (s->context != NULL) {
        SSL_CTX_free(s->context);
    }
    ERR_clear_error();
    if (s->temporary != NULL) {
        unlink(s->temporary);
        free(s->temporary);
        free(s->final);
    }
    drop_descriptors(s);
    if (s->rule_destroy != NULL) {
        s->rule_destroy(s->rule_data);
    }
    free(s->host);
    sinty_certificate_release(s->certificate);
    sinty_certificate_release(s->authority);
    if (s->zip != NULL) {
        if (s->kind == KIND_INFLATE || s->kind == KIND_EXPAND) {
            inflateEnd(s->zip);
        } else {
            deflateEnd(s->zip);
        }
        free(s->zip);
    }
    sinty_streams_release(s->base);
    free(s->ahead.data);
    free(s->behind.data);
    pthread_mutex_destroy(&s->lock);
    free(s);
}

static int64_t await_ssl(stream *s, int answer, const char *what) {
    int reason = SSL_get_error(s->ssl, answer);
    int saved = errno;
    unsigned long detail = ERR_peek_error();
    char text[256];
    ERR_error_string_n(detail, text, sizeof text);
    const char *cause = detail != 0 ? ERR_reason_error_string(detail) : NULL;
    ERR_clear_error();
    switch (reason) {
        case SSL_ERROR_WANT_READ:
            return SINTY_WANTS_INPUT;
        case SSL_ERROR_WANT_WRITE:
            return SINTY_WANTS_OUTPUT;
        case SSL_ERROR_ZERO_RETURN:
            return 0;
        case SSL_ERROR_SYSCALL:
            if (saved != 0) {
                fail(s, saved, what);
            } else {
                snprintf(s->message, sizeof s->message, "%s: %s", what, "The connection was closed");
                s->code = ECONNRESET;
            }
            return SINTY_FAILED;
        default:
            snprintf(s->message, sizeof s->message, "%s: %s", what, cause != NULL ? cause : text);
            s->code = EPROTO;
            return SINTY_FAILED;
    }
}

static int is_ready(int fd, short events) {
    struct pollfd wait = {.fd = fd, .events = events};
    return poll(&wait, 1, 0) > 0;
}

static int64_t raw_read(stream *s, uint8_t *target, size_t count);
static int64_t raw_write(stream *s, const uint8_t *data, size_t count);

static int64_t read_inflated(stream *s, uint8_t *target, size_t count) {
    stream *base = of(s->base);
    s->zip->next_out = target;
    s->zip->avail_out = (uInt)(count > INT_MAX ? INT_MAX : count);
    uInt asked = s->zip->avail_out;
    while (!s->zip_ended && s->zip->avail_out == asked) {
        if (run_size(&s->behind) == 0) {
            uint8_t *room = run_room(&s->behind, 65536);
            if (room == NULL) {
                fail(s, ENOMEM, "Error reading compressed data");
                return SINTY_FAILED;
            }
            pthread_mutex_lock(&base->lock);
            int64_t got = raw_read(base, room, 65536);
            if (got == SINTY_FAILED) {
                s->code = base->code;
                memcpy(s->message, base->message, sizeof s->message);
            }
            pthread_mutex_unlock(&base->lock);
            if (got < 0) {
                return got;
            }
            if (got == 0) {
                complain(s, EPIPE, "Need more input");
                return SINTY_FAILED;
            }
            s->behind.end += (size_t)got;
        }
        s->zip->next_in = s->behind.data + s->behind.start;
        s->zip->avail_in = (uInt)run_size(&s->behind);
        int status = inflate(s->zip, Z_NO_FLUSH);
        s->behind.start = s->behind.end - s->zip->avail_in;
        if (status == Z_STREAM_END) {
            s->zip_ended = 1;
        } else if (status != Z_OK && status != Z_BUF_ERROR) {
            complain(s, EILSEQ, "Invalid compressed data");
            return SINTY_FAILED;
        }
    }
    return (int64_t)(asked - s->zip->avail_out);
}

static int64_t raw_read(stream *s, uint8_t *target, size_t count) {
    if (run_size(&s->ahead) > 0) {
        return (int64_t)run_take(&s->ahead, target, count);
    }
    if (s->kind == KIND_MEMORY || count == 0) {
        return 0;
    }
    if (s->kind == KIND_INFLATE) {
        return read_inflated(s, target, count);
    }
    if (s->ssl != NULL) {
        size_t got = 0;
        errno = 0;
        int answer = SSL_read_ex(s->ssl, target, count, &got);
        return answer == 1 ? (int64_t)got : await_ssl(s, answer, "Error reading data from TLS socket");
    }
    for (;;) {
        if (s->kind == KIND_BORROWED && !is_ready(s->input, POLLIN)) {
            return SINTY_WANTS_INPUT;
        }
        ssize_t got = read(s->input, target, count);
        if (got >= 0) {
            return got;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return SINTY_WANTS_INPUT;
        }
        if (errno != EINTR) {
            fail(s, errno, s->kind == KIND_SOCKET ? "Error receiving data" : "Error reading from file descriptor");
            return SINTY_FAILED;
        }
    }
}

static int64_t push_behind(stream *s) {
    stream *base = of(s->base);
    while (run_size(&s->behind) > 0) {
        pthread_mutex_lock(&base->lock);
        int64_t sent = raw_write(base, s->behind.data + s->behind.start, run_size(&s->behind));
        if (sent == SINTY_FAILED) {
            s->code = base->code;
            memcpy(s->message, base->message, sizeof s->message);
        }
        pthread_mutex_unlock(&base->lock);
        if (sent < 0) {
            return sent;
        }
        s->behind.start += (size_t)sent;
    }
    return 0;
}

static int64_t deflate_run(stream *s, const uint8_t *data, size_t count, int flush) {
    int64_t pushed = push_behind(s);
    if (pushed < 0) {
        return pushed;
    }
    s->zip->next_in = (Bytef *)(uintptr_t)data;
    s->zip->avail_in = (uInt)count;
    int status = Z_OK;
    do {
        uint8_t *room = run_room(&s->behind, 65536);
        if (room == NULL) {
            fail(s, ENOMEM, "Error compressing data");
            return SINTY_FAILED;
        }
        s->zip->next_out = room;
        s->zip->avail_out = 65536;
        status = deflate(s->zip, flush);
        s->behind.end += 65536 - s->zip->avail_out;
    } while (s->zip->avail_out == 0 || (flush == Z_FINISH && status == Z_OK));
    if (flush == Z_FINISH) {
        s->zip_ended = 1;
    }
    return (int64_t)count;
}

static int64_t inflate_run(stream *s, const uint8_t *data, size_t count) {
    int64_t pushed = push_behind(s);
    if (pushed < 0) {
        return pushed;
    }
    s->zip->next_in = (Bytef *)(uintptr_t)data;
    s->zip->avail_in = (uInt)count;
    while (!s->zip_ended) {
        uint8_t *room = run_room(&s->behind, 65536);
        if (room == NULL) {
            fail(s, ENOMEM, "Error decompressing data");
            return SINTY_FAILED;
        }
        s->zip->next_out = room;
        s->zip->avail_out = 65536;
        int status = inflate(s->zip, Z_NO_FLUSH);
        s->behind.end += 65536 - s->zip->avail_out;
        if (status == Z_STREAM_END) {
            s->zip_ended = 1;
        } else if (status != Z_OK && status != Z_BUF_ERROR) {
            complain(s, EILSEQ, "Invalid compressed data");
            return SINTY_FAILED;
        } else if (s->zip->avail_out != 0) {
            break;
        }
    }
    return (int64_t)count;
}

static int64_t raw_write(stream *s, const uint8_t *data, size_t count) {
    if (count == 0) {
        return 0;
    }
    if (s->kind == KIND_MEMORY) {
        uint8_t *target = run_room(&s->ahead, count);
        if (target == NULL) {
            fail(s, ENOMEM, "Error writing to memory");
            return SINTY_FAILED;
        }
        memcpy(target, data, count);
        s->ahead.end += count;
        return (int64_t)count;
    }
    if (s->kind == KIND_DEFLATE) {
        return deflate_run(s, data, count > (1u << 30) ? (1u << 30) : count, Z_NO_FLUSH);
    }
    if (s->kind == KIND_EXPAND) {
        return inflate_run(s, data, count > (1u << 30) ? (1u << 30) : count);
    }
    if (s->ssl != NULL) {
        size_t sent = 0;
        errno = 0;
        int answer = SSL_write_ex(s->ssl, data, count, &sent);
        int64_t outcome = answer == 1 ? (int64_t)sent : await_ssl(s, answer, "Error writing data to TLS socket");
        if (outcome == 0) {
            fail(s, EPIPE, "Error writing data to TLS socket");
            return SINTY_FAILED;
        }
        return outcome;
    }
    if (s->kind == KIND_BORROWED) {
        if (!is_ready(s->output, POLLOUT)) {
            return SINTY_WANTS_OUTPUT;
        }
        count = count > PIPE_BUF ? PIPE_BUF : count;
    }
    for (;;) {
        ssize_t sent = s->kind == KIND_SOCKET ? send(s->output, data, count, MSG_NOSIGNAL) : write(s->output, data, count);
        if (sent >= 0) {
            return sent;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return SINTY_WANTS_OUTPUT;
        }
        if (errno != EINTR) {
            fail(s, errno, s->kind == KIND_SOCKET ? "Error sending data" : "Error writing to file descriptor");
            return SINTY_FAILED;
        }
    }
}

static int refuse_closed(stream *s, int closed) {
    if (closed) {
        complain(s, EBADF, "Stream is already closed");
    }
    return closed;
}

int64_t sinty_streams_read(uint64_t handle, uint8_t *target, uint64_t count) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    int64_t got = refuse_closed(s, s->input_closed) ? SINTY_FAILED : raw_read(s, target, (size_t)count);
    pthread_mutex_unlock(&s->lock);
    return got;
}

int64_t sinty_streams_write(uint64_t handle, const uint8_t *data, uint64_t count) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    int64_t sent = refuse_closed(s, s->output_closed) ? SINTY_FAILED : raw_write(s, data, (size_t)count);
    pthread_mutex_unlock(&s->lock);
    return sent;
}

int64_t sinty_streams_flush(uint64_t handle) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    int64_t done = 0;
    if (refuse_closed(s, s->output_closed)) {
        done = SINTY_FAILED;
    } else if (s->kind == KIND_DEFLATE || s->kind == KIND_EXPAND) {
        done = push_behind(s);
    }
    pthread_mutex_unlock(&s->lock);
    return done;
}

int64_t sinty_streams_fill(uint64_t handle, uint64_t count) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    int64_t got = SINTY_FAILED;
    if (!refuse_closed(s, s->input_closed)) {
        if (s->kind == KIND_MEMORY) {
            got = 0;
        } else {
            run kept = s->ahead;
            s->ahead = (run){0};
            uint8_t *room = run_room(&kept, (size_t)count);
            if (room == NULL) {
                fail(s, ENOMEM, "Error receiving data");
            } else {
                got = raw_read(s, room, (size_t)count);
            }
            free(s->ahead.data);
            if (got > 0) {
                kept.end += (size_t)got;
            }
            s->ahead = kept;
        }
    }
    pthread_mutex_unlock(&s->lock);
    return got;
}

uint64_t sinty_streams_buffered(uint64_t handle) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    uint64_t size = run_size(&s->ahead);
    pthread_mutex_unlock(&s->lock);
    return size;
}

int64_t sinty_streams_find(uint64_t handle, const fdn_string *stops, uint64_t from) {
    stream *s = of(handle);
    int64_t found = -1;
    pthread_mutex_lock(&s->lock);
    size_t size = run_size(&s->ahead);
    for (size_t i = (size_t)from; i < size && found < 0; ++i) {
        if (stops->length > 0 && memchr(stops->data, s->ahead.data[s->ahead.start + i], stops->length) != NULL) {
            found = (int64_t)i;
        }
    }
    pthread_mutex_unlock(&s->lock);
    return found;
}

int32_t sinty_streams_peek(uint64_t handle, uint64_t at) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    int32_t value = at < run_size(&s->ahead) ? s->ahead.data[s->ahead.start + at] : -1;
    pthread_mutex_unlock(&s->lock);
    return value;
}

void sinty_streams_take_text(uint64_t handle, uint64_t count, uint64_t skipped, fdn_string *result) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    size_t size = run_size(&s->ahead);
    size_t length = count < size ? (size_t)count : size;
    const char *from = s->ahead.data != NULL ? (const char *)s->ahead.data + s->ahead.start : "";
    sinty_streams_give(result, from, strnlen(from, length));
    run_take(&s->ahead, NULL, length + (size_t)skipped);
    pthread_mutex_unlock(&s->lock);
}

int32_t sinty_streams_newline(uint64_t handle) { return of(handle)->newline; }

void sinty_streams_set_newline(uint64_t handle, int32_t value) { of(handle)->newline = value; }

uint32_t sinty_streams_timeout(uint64_t handle) { return of(handle)->timeout; }

void sinty_streams_set_timeout(uint64_t handle, uint32_t seconds) { of(handle)->timeout = seconds; }

int32_t sinty_streams_descriptor(uint64_t handle, int32_t output) {
    stream *s = of(handle);
    while (s->base != 0) {
        s = of(s->base);
    }
    return output ? s->output : s->input;
}

void sinty_streams_waiting(uint64_t handle, int32_t change) {
    stream *s = of(handle);
    while (s->base != 0) {
        s = of(s->base);
    }
    atomic_fetch_add(&s->waiting, change);
}

int32_t sinty_streams_code(uint64_t handle) { return of(handle)->code; }

void sinty_streams_message(uint64_t handle, fdn_string *result) {
    stream *s = of(handle);
    sinty_streams_give(result, s->message, strlen(s->message));
}

int32_t sinty_streams_is_closed(uint64_t handle) {
    stream *s = of(handle);
    return s->input_closed && s->output_closed;
}

int64_t sinty_streams_close(uint64_t handle, int32_t input, int32_t output) {
    stream *s = of(handle);
    int64_t done = 0;
    pthread_mutex_lock(&s->lock);
    if (output && !s->output_closed) {
        if (s->kind == KIND_DEFLATE) {
            if (!s->zip_ended) {
                done = deflate_run(s, NULL, 0, Z_FINISH);
            }
            if (done >= 0) {
                done = push_behind(s);
            }
        }
        if (s->kind == KIND_EXPAND) {
            done = push_behind(s);
            if (done >= 0 && !s->zip_ended) {
                complain(s, EPIPE, "Need more input");
                done = SINTY_FAILED;
            }
        }
        if (done == SINTY_WANTS_INPUT || done == SINTY_WANTS_OUTPUT) {
            pthread_mutex_unlock(&s->lock);
            return done;
        }
        if (s->ssl != NULL && SSL_is_init_finished(s->ssl)) {
            SSL_shutdown(s->ssl);
            ERR_clear_error();
        }
        int bad = settle_file(s);
        if (bad != 0) {
            fail(s, bad, "Error closing file");
            done = SINTY_FAILED;
        }
        s->output_closed = 1;
        if (s->output >= 0 && s->output != s->input && s->kind != KIND_BORROWED) {
            close(s->output);
            s->output = -1;
        }
        if (!input && !s->input_closed && s->kind == KIND_SOCKET && s->ssl == NULL) {
            shutdown(s->output, SHUT_WR);
        }
    }
    if (input && !s->input_closed) {
        s->input_closed = 1;
        if (s->input >= 0 && s->input != s->output && s->kind != KIND_BORROWED) {
            close(s->input);
            s->input = -1;
        }
    }
    if (s->input_closed && s->output_closed) {
        drop_descriptors(s);
    }
    uint64_t base = s->base;
    pthread_mutex_unlock(&s->lock);
    if (base != 0 && done >= 0) {
        done = sinty_streams_close(base, input, output);
    }
    return done;
}

uint64_t sinty_streams_memory_size(uint64_t handle) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    uint64_t size = run_size(&s->ahead) + s->stolen;
    pthread_mutex_unlock(&s->lock);
    return size;
}

void sinty_streams_steal(uint64_t handle, uint8_t *target, uint64_t count) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    s->stolen += run_take(&s->ahead, target, (size_t)count);
    pthread_mutex_unlock(&s->lock);
}

uint64_t sinty_streams_zip(uint64_t base, int32_t inflating, int32_t format, int32_t level) {
    static const int windows[] = {15, 15 + 16, -15};
    stream *s = blank(inflating ? KIND_INFLATE : KIND_DEFLATE);
    if (s == NULL) {
        return 0;
    }
    s->zip = calloc(1, sizeof *s->zip);
    int window = windows[format >= 0 && format < 3 ? format : 0];
    if (s->zip == NULL ||
        (inflating ? inflateInit2(s->zip, window) : deflateInit2(s->zip, level, Z_DEFLATED, window, 8, Z_DEFAULT_STRATEGY)) !=
            Z_OK) {
        free(s->zip);
        s->zip = NULL;
        sinty_streams_release((uint64_t)(uintptr_t)s);
        return 0;
    }
    s->input_closed = !inflating;
    s->output_closed = inflating;
    s->base = sinty_streams_retain(base);
    return (uint64_t)(uintptr_t)s;
}

uint64_t sinty_streams_expand(uint64_t base, int32_t format) {
    stream *s = of(sinty_streams_zip(base, 1, format, 0));
    if (s != NULL) {
        s->kind = KIND_EXPAND;
        s->input_closed = 1;
        s->output_closed = 0;
    }
    return (uint64_t)(uintptr_t)s;
}

uint64_t sinty_streams_open_file(const fdn_string *path, int32_t how, int32_t *code) {
    char *name = sinty_streams_text(path);
    char *temporary = NULL;
    int fd = -1;
    *code = 0;
    if (name == NULL) {
        *code = ENOMEM;
        return 0;
    }
    if (how == 0) {
        fd = open(name, O_RDONLY | O_CLOEXEC);
        struct stat about;
        if (fd >= 0 && fstat(fd, &about) == 0 && S_ISDIR(about.st_mode)) {
            close(fd);
            fd = -1;
            errno = EISDIR;
        }
    } else if (how == 1) {
        fd = open(name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    } else if (how == 2) {
        fd = open(name, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0666);
    } else if (how == 3 || how == 5) {
        char *real = realpath(name, NULL);
        if (real != NULL) {
            free(name);
            name = real;
        }
        struct stat about;
        int known = stat(name, &about) == 0;
        if (known && !S_ISREG(about.st_mode)) {
            fd = S_ISDIR(about.st_mode) ? -1 : open(name, O_WRONLY | O_CLOEXEC);
            if (S_ISDIR(about.st_mode)) {
                errno = EISDIR;
            }
        } else if (asprintf(&temporary, "%s.XXXXXX", name) >= 0) {
            fd = mkostemp(temporary, O_CLOEXEC);
            if (fd >= 0) {
                mode_t mask = umask(0);
                umask(mask);
                fchmod(fd, known ? about.st_mode & 07777 : (how == 5 ? 0600 : 0666) & ~mask);
            } else {
                int saved = errno;
                free(temporary);
                temporary = NULL;
                fd = known ? open(name, O_WRONLY | O_TRUNC | O_CLOEXEC) : -1;
                if (!known) {
                    errno = saved;
                }
            }
        }
    } else {
        fd = open(name, O_RDWR | O_CLOEXEC);
    }
    if (fd < 0) {
        *code = errno;
        free(name);
        return 0;
    }
    uint64_t made = sinty_streams_adopt(how == 0 || how == 4 ? fd : -1, how == 0 ? -1 : fd, KIND_DESCRIPTOR);
    if (made == 0) {
        *code = ENOMEM;
        close(fd);
        free(name);
        return 0;
    }
    if (temporary != NULL) {
        of(made)->temporary = temporary;
        of(made)->final = name;
    } else {
        free(name);
    }
    return made;
}

int64_t sinty_streams_seek(uint64_t handle, int64_t offset, int32_t from) {
    stream *s = of(handle);
    static const int origins[] = {SEEK_CUR, SEEK_SET, SEEK_END};
    pthread_mutex_lock(&s->lock);
    int fd = s->input >= 0 ? s->input : s->output;
    int origin = origins[from >= 0 && from < 3 ? from : 1];
    int64_t at = SINTY_FAILED;
    if (s->kind != KIND_DESCRIPTOR || fd < 0) {
        complain(s, ESPIPE, "Seek not supported on stream");
    } else {
        if (origin == SEEK_CUR) {
            offset -= (int64_t)run_size(&s->ahead);
        }
        at = lseek(fd, offset, origin);
        if (at < 0) {
            fail(s, errno, "Error seeking in file");
        } else {
            s->ahead.start = s->ahead.end = 0;
        }
    }
    pthread_mutex_unlock(&s->lock);
    return at;
}

int32_t sinty_streams_truncate(uint64_t handle, int64_t size) {
    stream *s = of(handle);
    if (s->output < 0 || ftruncate(s->output, size) != 0) {
        fail(s, s->output < 0 ? EBADF : errno, "Error truncating file");
        return -1;
    }
    return 0;
}

int32_t sinty_streams_poll(int32_t fd, uint32_t events, int32_t stopper, int64_t milliseconds) {
    struct pollfd waits[2] = {{.fd = fd, .events = (short)events}, {.fd = stopper, .events = POLLIN}};
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    int64_t left = milliseconds > 0 ? milliseconds : -1;
    for (;;) {
        int ready = poll(waits, stopper >= 0 ? 2 : 1, left > INT_MAX ? INT_MAX : (int)left);
        if (ready > 0) {
            return (stopper >= 0 && waits[1].revents != 0) ? 0x10000 : (int32_t)(uint16_t)waits[0].revents;
        }
        if (ready == 0) {
            return 0;
        }
        if (errno != EINTR) {
            return POLLERR;
        }
        if (milliseconds > 0) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            left = milliseconds - ((now.tv_sec - start.tv_sec) * 1000 + (now.tv_nsec - start.tv_nsec) / 1000000);
            if (left <= 0) {
                return 0;
            }
        }
    }
}

static identity *identity_of(uint64_t handle) { return (identity *)(uintptr_t)handle; }

static uint64_t keep_identity(X509 *certificate, EVP_PKEY *key, STACK_OF(X509) *chain) {
    identity *made = certificate != NULL ? calloc(1, sizeof *made) : NULL;
    if (made == NULL) {
        X509_free(certificate);
        EVP_PKEY_free(key);
        sk_X509_pop_free(chain, X509_free);
        return 0;
    }
    atomic_init(&made->owners, 1);
    made->certificate = certificate;
    made->key = key;
    made->chain = chain;
    return (uint64_t)(uintptr_t)made;
}

uint64_t sinty_certificate_read(const uint8_t *data, uint64_t length) {
    BIO *source = BIO_new_mem_buf(data, (int)length);
    if (source == NULL) {
        return 0;
    }
    X509 *certificate = PEM_read_bio_X509(source, NULL, NULL, NULL);
    STACK_OF(X509) *chain = sk_X509_new_null();
    X509 *next;
    while (certificate != NULL && (next = PEM_read_bio_X509(source, NULL, NULL, NULL)) != NULL) {
        sk_X509_push(chain, next);
    }
    BIO_free(source);
    EVP_PKEY *key = NULL;
    source = BIO_new_mem_buf(data, (int)length);
    if (source != NULL) {
        key = PEM_read_bio_PrivateKey(source, NULL, NULL, NULL);
        BIO_free(source);
    }
    if (certificate == NULL) {
        const unsigned char *at = data;
        certificate = d2i_X509(NULL, &at, (long)length);
    }
    ERR_clear_error();
    return keep_identity(certificate, key, chain);
}

uint64_t sinty_certificate_make(const fdn_string *name, int32_t days) {
    char *host = sinty_streams_text(name);
    EVP_PKEY *key = EVP_EC_gen("P-256");
    X509 *made = X509_new();
    unsigned char serial[16];
    int good = 0;
    if (host != NULL && key != NULL && made != NULL && RAND_bytes(serial, sizeof serial) == 1) {
        serial[0] &= 0x7F;
        BIGNUM *number = BN_bin2bn(serial, sizeof serial, NULL);
        BN_to_ASN1_INTEGER(number, X509_get_serialNumber(made));
        BN_free(number);
        X509_set_version(made, X509_VERSION_3);
        X509_gmtime_adj(X509_getm_notBefore(made), -3600);
        X509_gmtime_adj(X509_getm_notAfter(made), (long)days * 86400);
        X509_set_pubkey(made, key);
        X509_NAME *subject = X509_get_subject_name(made);
        X509_NAME_add_entry_by_txt(subject, "CN", MBSTRING_UTF8, (const unsigned char *)host, -1, -1, 0);
        X509_set_issuer_name(made, subject);
        ASN1_OCTET_STRING *address = a2i_IPADDRESS(host);
        char other[300];
        snprintf(other, sizeof other, "%s:%.250s", address != NULL ? "IP" : "DNS", host);
        ASN1_OCTET_STRING_free(address);
        X509_EXTENSION *names = X509V3_EXT_conf_nid(NULL, NULL, NID_subject_alt_name, other);
        if (names != NULL) {
            X509_add_ext(made, names, -1);
            X509_EXTENSION_free(names);
        }
        good = X509_sign(made, key, EVP_sha256()) > 0;
    }
    ERR_clear_error();
    free(host);
    if (!good) {
        X509_free(made);
        made = NULL;
    }
    return keep_identity(made, key, sk_X509_new_null());
}

void sinty_certificate_key(uint64_t handle, fdn_string *result) {
    BIO *sink = BIO_new(BIO_s_mem());
    if (sink == NULL) {
        return;
    }
    char *text = NULL;
    if (identity_of(handle)->key != NULL) {
        PEM_write_bio_PrivateKey(sink, identity_of(handle)->key, NULL, NULL, 0, NULL, NULL);
    }
    long length = BIO_get_mem_data(sink, &text);
    if (length > 0) {
        sinty_streams_give(result, text, (size_t)length);
    }
    BIO_free(sink);
}

uint64_t sinty_certificate_retain(uint64_t handle) {
    if (handle != 0) {
        atomic_fetch_add(&identity_of(handle)->owners, 1);
    }
    return handle;
}

void sinty_certificate_release(uint64_t handle) {
    identity *held = identity_of(handle);
    if (held == NULL || atomic_fetch_sub(&held->owners, 1) != 1) {
        return;
    }
    X509_free(held->certificate);
    EVP_PKEY_free(held->key);
    sk_X509_pop_free(held->chain, X509_free);
    free(held);
}

uint64_t sinty_certificate_der(uint64_t handle, uint8_t *target, uint64_t room) {
    int length = i2d_X509(identity_of(handle)->certificate, NULL);
    if (length > 0 && (uint64_t)length <= room) {
        unsigned char *at = target;
        i2d_X509(identity_of(handle)->certificate, &at);
    }
    return length > 0 ? (uint64_t)length : 0;
}

void sinty_certificate_pem(uint64_t handle, fdn_string *result) {
    BIO *sink = BIO_new(BIO_s_mem());
    if (sink == NULL) {
        return;
    }
    char *text = NULL;
    PEM_write_bio_X509(sink, identity_of(handle)->certificate);
    long length = BIO_get_mem_data(sink, &text);
    if (length > 0) {
        sinty_streams_give(result, text, (size_t)length);
    }
    BIO_free(sink);
}

void sinty_certificate_name(uint64_t handle, int32_t issuer, fdn_string *result) {
    X509 *certificate = identity_of(handle)->certificate;
    BIO *sink = BIO_new(BIO_s_mem());
    if (sink == NULL) {
        return;
    }
    char *text = NULL;
    X509_NAME_print_ex(sink, issuer ? X509_get_issuer_name(certificate) : X509_get_subject_name(certificate), 0,
                       XN_FLAG_RFC2253 & ~ASN1_STRFLGS_ESC_MSB);
    long length = BIO_get_mem_data(sink, &text);
    if (length > 0) {
        sinty_streams_give(result, text, (size_t)length);
    }
    BIO_free(sink);
}

static int accept_all(int verified, X509_STORE_CTX *context) {
    (void)verified;
    (void)context;
    return 1;
}

static int32_t flag_of(int code) {
    switch (code) {
        case X509_V_OK:
            return 0;
        case X509_V_ERR_CERT_NOT_YET_VALID:
            return 4;
        case X509_V_ERR_CERT_HAS_EXPIRED:
            return 8;
        case X509_V_ERR_CERT_REVOKED:
            return 16;
        case X509_V_ERR_CA_MD_TOO_WEAK:
        case X509_V_ERR_CA_KEY_TOO_SMALL:
        case X509_V_ERR_EE_KEY_TOO_SMALL:
            return 32;
        case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT:
        case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
        case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE:
        case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
        case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN:
        case X509_V_ERR_CERT_UNTRUSTED:
        case X509_V_ERR_INVALID_CA:
            return 1;
        default:
            return 64;
    }
}

static int collect_flags(int verified, X509_STORE_CTX *context) {
    if (!verified) {
        int32_t *flags = X509_STORE_CTX_get_app_data(context);
        if (flags != NULL) {
            *flags |= flag_of(X509_STORE_CTX_get_error(context));
        }
    }
    return 1;
}

int32_t sinty_certificate_verify(uint64_t handle, const fdn_string *host, uint64_t authority) {
    identity *held = identity_of(handle);
    int32_t flags = 0;
    X509_STORE *store = X509_STORE_new();
    X509_STORE_CTX *context = X509_STORE_CTX_new();
    if (store == NULL || context == NULL) {
        X509_STORE_free(store);
        X509_STORE_CTX_free(context);
        return 64;
    }
    if (authority != 0) {
        identity *root = identity_of(authority);
        X509_STORE_add_cert(store, root->certificate);
        for (int i = 0; i < sk_X509_num(root->chain); ++i) {
            X509_STORE_add_cert(store, sk_X509_value(root->chain, i));
        }
    } else {
        X509_STORE_set_default_paths(store);
    }
    X509_STORE_CTX_init(context, store, held->certificate, held->chain);
    X509_STORE_CTX_set_app_data(context, &flags);
    X509_STORE_CTX_set_verify_cb(context, collect_flags);
    if (X509_verify_cert(context) != 1 && flags == 0) {
        flags = 1;
    }
    X509_STORE_CTX_free(context);
    X509_STORE_free(store);
    if (host->length > 0) {
        char *name = sinty_streams_text(host);
        if (name == NULL ||
            (X509_check_ip_asc(held->certificate, name, 0) != 1 && X509_check_host(held->certificate, name, 0, 0, NULL) != 1)) {
            flags |= 2;
        }
        free(name);
    }
    ERR_clear_error();
    return flags;
}

int32_t sinty_certificate_same(uint64_t left, uint64_t right) {
    return X509_cmp(identity_of(left)->certificate, identity_of(right)->certificate) == 0;
}

uint64_t sinty_streams_peer(uint64_t handle) {
    stream *s = of(handle);
    if (s->ssl == NULL) {
        return 0;
    }
    X509 *peer = SSL_get1_peer_certificate(s->ssl);
    STACK_OF(X509) *chain = peer != NULL ? SSL_get_peer_cert_chain(s->ssl) : NULL;
    return keep_identity(peer, NULL, chain != NULL ? X509_chain_up_ref(chain) : sk_X509_new_null());
}

void sinty_streams_secure(uint64_t handle, int32_t server, const fdn_string *host) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    free(s->host);
    s->host = sinty_streams_text(host);
    s->server = server;
    s->secure = 1;
    pthread_mutex_unlock(&s->lock);
}

int32_t sinty_streams_unsafe(uint64_t handle) { return of(handle)->secure; }

void sinty_streams_demand(uint64_t handle) { of(handle)->demand = 1; }

int32_t sinty_streams_demands(uint64_t handle) { return of(handle)->demand; }

int32_t sinty_streams_is_server(uint64_t handle) { return of(handle)->server; }

int32_t sinty_streams_is_secure(uint64_t handle) { return of(handle)->ssl != NULL && of(handle)->secure == 0; }

void sinty_streams_host(uint64_t handle, fdn_string *result) {
    const char *host = of(handle)->host != NULL ? of(handle)->host : "";
    sinty_streams_give(result, host, strlen(host));
}

void sinty_streams_set_certificate(uint64_t handle, uint64_t certificate) {
    sinty_certificate_retain(certificate);
    sinty_certificate_release(of(handle)->certificate);
    of(handle)->certificate = certificate;
}

uint64_t sinty_streams_certificate(uint64_t handle) { return sinty_certificate_retain(of(handle)->certificate); }

void sinty_streams_set_authority(uint64_t handle, uint64_t authority) {
    sinty_certificate_retain(authority);
    sinty_certificate_release(of(handle)->authority);
    of(handle)->authority = authority;
}

uint64_t sinty_streams_authority(uint64_t handle) { return sinty_certificate_retain(of(handle)->authority); }

void sinty_streams_set_rule(uint64_t handle, int32_t (*rule)(uint64_t, int32_t, void *), void *data, void (*destroy)(void *)) {
    stream *s = of(handle);
    if (s->rule_destroy != NULL) {
        s->rule_destroy(s->rule_data);
    }
    s->rule = rule;
    s->rule_data = data;
    s->rule_destroy = destroy;
}

int32_t sinty_streams_ask_rule(uint64_t handle, uint64_t certificate, int32_t flags) {
    const stream *s = of(handle);
    return s->rule != NULL && s->rule(sinty_certificate_retain(certificate), flags, s->rule_data) != 0;
}

void sinty_streams_trust(uint64_t handle) { of(handle)->secure = 0; }

int32_t sinty_streams_begin_tls(uint64_t handle) {
    stream *s = of(handle);
    int32_t status = -1;
    pthread_mutex_lock(&s->lock);
    if (s->ssl != NULL && s->secure == 2) {
        pthread_mutex_unlock(&s->lock);
        return 0;
    }
    int server = s->server;
    uint64_t own = s->certificate;
    SSL_CTX *context = s->ssl == NULL ? SSL_CTX_new(server ? TLS_server_method() : TLS_client_method()) : NULL;
    SSL *ssl = NULL;
    if (context != NULL) {
        SSL_CTX_set_options(context, SSL_OP_IGNORE_UNEXPECTED_EOF);
        SSL_CTX_set_mode(context, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
        int check = server ? SSL_VERIFY_NONE : SSL_VERIFY_PEER;
        if (server && s->demand) {
            check = SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT;
            SSL_CTX_set_options(context, SSL_OP_NO_TICKET);
            SSL_CTX_set_num_tickets(context, 0);
            SSL_CTX_set_session_cache_mode(context, SSL_SESS_CACHE_OFF);
        }
        SSL_CTX_set_verify(context, check, accept_all);
        identity *held = identity_of(own);
        if (held != NULL && held->key != NULL) {
            SSL_CTX_use_certificate(context, held->certificate);
            SSL_CTX_use_PrivateKey(context, held->key);
            for (int i = 0; i < sk_X509_num(held->chain); ++i) {
                SSL_CTX_add1_chain_cert(context, sk_X509_value(held->chain, i));
            }
        }
        ssl = SSL_new(context);
    }
    if (ssl != NULL && s->input >= 0 && s->output >= 0) {
        const char *name = s->host;
        ASN1_OCTET_STRING *address = name != NULL ? a2i_IPADDRESS(name) : NULL;
        if (!server && name != NULL && name[0] != '\0' && address == NULL) {
            SSL_set_tlsext_host_name(ssl, name);
        }
        ASN1_OCTET_STRING_free(address);
        SSL_set_rfd(ssl, s->input);
        SSL_set_wfd(ssl, s->output);
        if (server) {
            SSL_set_accept_state(ssl);
        } else {
            SSL_set_connect_state(ssl);
        }
        s->context = context;
        s->ssl = ssl;
        s->secure = 2;
        status = 0;
    } else {
        SSL_free(ssl);
        SSL_CTX_free(context);
        complain(s, EPROTO, "Could not create TLS connection");
    }
    ERR_clear_error();
    pthread_mutex_unlock(&s->lock);
    return status;
}

int64_t sinty_streams_handshake(uint64_t handle) {
    stream *s = of(handle);
    pthread_mutex_lock(&s->lock);
    errno = 0;
    int answer = SSL_do_handshake(s->ssl);
    int64_t outcome = answer == 1 ? 1 : await_ssl(s, answer, "Error performing TLS handshake");
    if (outcome == 0) {
        complain(s, EPROTO, "Peer failed to perform TLS handshake");
        outcome = SINTY_FAILED;
    }
    pthread_mutex_unlock(&s->lock);
    return outcome;
}

typedef struct source_link {
    uint64_t number;
    uint64_t ending;
    struct source_link *next;
} source_link;

typedef struct {
    atomic_int owners;
    atomic_int cancelled;
    int event;
    pthread_mutex_t lock;
    uint64_t numbers;
    source_link *links;
} stopper;

static stopper *stopper_of(uint64_t handle) { return (stopper *)(uintptr_t)handle; }

uint64_t sinty_stopper_new(void) {
    stopper *made = calloc(1, sizeof *made);
    if (made == NULL) {
        return 0;
    }
    atomic_init(&made->owners, 1);
    pthread_mutex_init(&made->lock, NULL);
    made->event = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    return (uint64_t)(uintptr_t)made;
}

uint64_t sinty_stopper_retain(uint64_t handle) {
    if (handle != 0) {
        atomic_fetch_add(&stopper_of(handle)->owners, 1);
    }
    return handle;
}

int32_t sinty_stopper_cancel(uint64_t handle);

void sinty_stopper_release(uint64_t handle) {
    stopper *held = stopper_of(handle);
    if (held == NULL || atomic_fetch_sub(&held->owners, 1) != 1) {
        return;
    }
    while (held->links != NULL) {
        source_link *gone = held->links;
        held->links = gone->next;
        sinty_stopper_cancel(gone->ending);
        sinty_stopper_release(gone->ending);
        free(gone);
    }
    if (held->event >= 0) {
        close(held->event);
    }
    pthread_mutex_destroy(&held->lock);
    free(held);
}

uint64_t sinty_stopper_link(uint64_t handle, uint64_t ending, int32_t *event) {
    stopper *held = stopper_of(handle);
    source_link *made = calloc(1, sizeof *made);
    *event = fcntl(held->event, F_DUPFD_CLOEXEC, 0);
    if (made == NULL) {
        return 0;
    }
    made->ending = sinty_stopper_retain(ending);
    pthread_mutex_lock(&held->lock);
    made->number = ++held->numbers;
    made->next = held->links;
    held->links = made;
    pthread_mutex_unlock(&held->lock);
    return made->number;
}

void sinty_stopper_unlink(uint64_t handle, uint64_t number) {
    stopper *held = stopper_of(handle);
    if (held == NULL) {
        return;
    }
    pthread_mutex_lock(&held->lock);
    source_link **place = &held->links;
    while (*place != NULL && (*place)->number != number) {
        place = &(*place)->next;
    }
    source_link *found = *place;
    if (found != NULL) {
        *place = found->next;
    }
    pthread_mutex_unlock(&held->lock);
    if (found != NULL) {
        sinty_stopper_cancel(found->ending);
        sinty_stopper_release(found->ending);
        free(found);
    }
}

int32_t sinty_stopper_cancel(uint64_t handle) {
    if (handle == 0 || atomic_exchange(&stopper_of(handle)->cancelled, 1) != 0) {
        return 0;
    }
    uint64_t one = 1;
    ssize_t written = write(stopper_of(handle)->event, &one, sizeof one);
    (void)written;
    return 1;
}

void sinty_stopper_reset(uint64_t handle) {
    uint64_t seen;
    if (handle != 0 && atomic_exchange(&stopper_of(handle)->cancelled, 0) != 0) {
        while (read(stopper_of(handle)->event, &seen, sizeof seen) > 0) {
        }
    }
}

int32_t sinty_stopper_cancelled(uint64_t handle) {
    return handle != 0 && atomic_load(&stopper_of(handle)->cancelled) != 0;
}

int32_t sinty_stopper_descriptor(uint64_t handle) { return handle != 0 ? stopper_of(handle)->event : -1; }

uint32_t sinty_streams_crc32(uint32_t sum, const uint8_t *data, uint64_t length) {
    return (uint32_t)crc32_z(sum, data, (size_t)length);
}
