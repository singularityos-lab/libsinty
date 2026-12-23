#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <openssl/err.h>
#include <openssl/ssl.h>

typedef struct {
    int fd;
    SSL_CTX *context;
    SSL *ssl;
    char error[512];
} sinty_net_stream;

static void stream_fail(sinty_net_stream *stream, const char *message) {
    snprintf(stream->error, sizeof stream->error, "%s", message);
}

static int connect_within(const struct addrinfo *address, int timeout_ms) {
    int fd = socket(address->ai_family, address->ai_socktype | SOCK_CLOEXEC, address->ai_protocol);
    if (fd < 0) {
        return -1;
    }
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(fd);
        return -1;
    }
    if (connect(fd, address->ai_addr, address->ai_addrlen) < 0) {
        if (errno != EINPROGRESS) {
            close(fd);
            return -1;
        }
        struct pollfd wait = {.fd = fd, .events = POLLOUT};
        int ready;
        do {
            ready = poll(&wait, 1, timeout_ms > 0 ? timeout_ms : -1);
        } while (ready < 0 && errno == EINTR);
        if (ready <= 0) {
            close(fd);
            errno = ready == 0 ? ETIMEDOUT : errno;
            return -1;
        }
        int failure = 0;
        socklen_t size = sizeof failure;
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &failure, &size) < 0 || failure != 0) {
            close(fd);
            errno = failure;
            return -1;
        }
    }
    if (fcntl(fd, F_SETFL, flags) < 0) {
        close(fd);
        return -1;
    }
    if (timeout_ms > 0) {
        struct timeval limit = {.tv_sec = timeout_ms / 1000, .tv_usec = 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    }
    return fd;
}

static int open_socket(sinty_net_stream *stream, const char *host, uint16_t port, uint32_t timeout_seconds) {
    char service[8];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *found = NULL;
    int status = getaddrinfo(host, service, &hints, &found);
    if (status != 0) {
        snprintf(stream->error, sizeof stream->error, "Error resolving \xe2\x80\x9c%s\xe2\x80\x9d: %s", host,
                 gai_strerror(status));
        return -1;
    }
    int fd = -1;
    int last = ECONNREFUSED;
    for (const struct addrinfo *each = found; each != NULL; each = each->ai_next) {
        fd = connect_within(each, (int)(timeout_seconds * 1000));
        if (fd >= 0) {
            break;
        }
        last = errno;
    }
    freeaddrinfo(found);
    if (fd < 0) {
        snprintf(stream->error, sizeof stream->error, "Could not connect to %s: %s", host, strerror(last));
    }
    return fd;
}

static int is_address(const char *host) {
    unsigned char buffer[sizeof(struct in6_addr)];
    return inet_pton(AF_INET, host, buffer) == 1 || inet_pton(AF_INET6, host, buffer) == 1;
}

static int start_tls(sinty_net_stream *stream, const char *host, int32_t trust_any) {
    stream->context = SSL_CTX_new(TLS_client_method());
    if (stream->context == NULL) {
        stream_fail(stream, "Could not start TLS");
        return -1;
    }
    SSL_CTX_set_options(stream->context, SSL_OP_IGNORE_UNEXPECTED_EOF);
    if (trust_any) {
        SSL_CTX_set_verify(stream->context, SSL_VERIFY_NONE, NULL);
    } else {
        SSL_CTX_set_default_verify_paths(stream->context);
        SSL_CTX_set_verify(stream->context, SSL_VERIFY_PEER, NULL);
    }
    stream->ssl = SSL_new(stream->context);
    if (stream->ssl == NULL) {
        stream_fail(stream, "Could not start TLS");
        return -1;
    }
    if (!is_address(host)) {
        SSL_set_tlsext_host_name(stream->ssl, host);
    }
    if (!trust_any) {
        SSL_set1_host(stream->ssl, host);
    }
    SSL_set_fd(stream->ssl, stream->fd);
    if (SSL_connect(stream->ssl) != 1) {
        stream_fail(stream, "The TLS handshake failed");
        ERR_clear_error();
        return -1;
    }
    return 0;
}

uint64_t sinty_net_stream_open(const char *host, uint16_t port, int32_t tls, int32_t trust_any,
                               uint32_t timeout_seconds) {
    sinty_net_stream *stream = calloc(1, sizeof *stream);
    if (stream == NULL) {
        return 0;
    }
    stream->fd = open_socket(stream, host, port, timeout_seconds);
    if (stream->fd >= 0 && tls && start_tls(stream, host, trust_any) != 0) {
        close(stream->fd);
        stream->fd = -1;
    }
    return (uint64_t)(uintptr_t)stream;
}

int32_t sinty_net_stream_ok(uint64_t handle) {
    const sinty_net_stream *stream = (const sinty_net_stream *)(uintptr_t)handle;
    return stream != NULL && stream->fd >= 0;
}

const char *sinty_net_stream_error(uint64_t handle) {
    const sinty_net_stream *stream = (const sinty_net_stream *)(uintptr_t)handle;
    if (stream == NULL) {
        return "Could not connect";
    }
    return stream->error[0] != '\0' ? stream->error : "Could not connect";
}

int32_t sinty_net_stream_write(uint64_t handle, const uint8_t *data, uint64_t length) {
    sinty_net_stream *stream = (sinty_net_stream *)(uintptr_t)handle;
    if (stream == NULL || stream->fd < 0) {
        return -1;
    }
    uint64_t sent = 0;
    while (sent < length) {
        if (stream->ssl != NULL) {
            size_t written = 0;
            if (SSL_write_ex(stream->ssl, data + sent, (size_t)(length - sent), &written) != 1) {
                ERR_clear_error();
                stream_fail(stream, "Could not send");
                return -1;
            }
            sent += written;
            continue;
        }
        ssize_t count = send(stream->fd, data + sent, (size_t)(length - sent), MSG_NOSIGNAL);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            stream_fail(stream, "Could not send");
            return -1;
        }
        sent += (uint64_t)count;
    }
    return 0;
}

int64_t sinty_net_stream_read(uint64_t handle, uint8_t *buffer, uint64_t capacity) {
    sinty_net_stream *stream = (sinty_net_stream *)(uintptr_t)handle;
    if (stream == NULL || stream->fd < 0) {
        return -1;
    }
    for (;;) {
        if (stream->ssl != NULL) {
            size_t count = 0;
            if (SSL_read_ex(stream->ssl, buffer, (size_t)capacity, &count) != 1) {
                int reason = SSL_get_error(stream->ssl, 0);
                ERR_clear_error();
                if (reason == SSL_ERROR_ZERO_RETURN) {
                    return 0;
                }
                stream_fail(stream, "Could not receive");
                return -1;
            }
            return (int64_t)count;
        }
        ssize_t got = recv(stream->fd, buffer, (size_t)capacity, 0);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            stream_fail(stream, errno == EAGAIN || errno == EWOULDBLOCK ? "The server did not answer in time"
                                                                          : "Could not receive");
            return -1;
        }
        return (int64_t)got;
    }
}

uint8_t *sinty_net_buffer_new(uint64_t size) {
    return malloc(size > 0 ? (size_t)size : 1);
}

void sinty_net_buffer_free(uint8_t *buffer) {
    free(buffer);
}

void sinty_net_stream_close(uint64_t handle) {
    sinty_net_stream *stream = (sinty_net_stream *)(uintptr_t)handle;
    if (stream == NULL) {
        return;
    }
    if (stream->ssl != NULL) {
        SSL_shutdown(stream->ssl);
        SSL_free(stream->ssl);
        ERR_clear_error();
    }
    if (stream->context != NULL) {
        SSL_CTX_free(stream->context);
    }
    if (stream->fd >= 0) {
        close(stream->fd);
    }
    free(stream);
}

/* The descriptor to wait on, or -1 when decrypted bytes are ready without waiting. */
int32_t sinty_net_stream_socket(uint64_t handle) {
    const sinty_net_stream *stream = (const sinty_net_stream *)(uintptr_t)handle;
    if (stream == NULL || stream->fd < 0) {
        return -2;
    }
    if (stream->ssl != NULL && SSL_pending(stream->ssl) > 0) {
        return -1;
    }
    return stream->fd;
}
