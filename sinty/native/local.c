#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

extern bool foundation_runtime_cancellation_requested(uint64_t handle);

static bool cancelled(uint64_t token)
{
    return token != 0 && foundation_runtime_cancellation_requested(token);
}

static int64_t monotonic_ms(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return time.tv_sec * INT64_C(1000) + time.tv_nsec / 1000000;
}

/* A cancellation gives no event: look for it often at first, then rarely, so
 * that a request that waits for minutes does not keep the processor awake. */
static int cancellation_pause(int64_t started)
{
    return monotonic_ms() - started < 1000 ? 25 : 500;
}

static int wait_socket(int fd, short events, int64_t deadline, uint64_t token)
{
    struct pollfd poller = { .fd = fd, .events = events };
    int64_t started = monotonic_ms();
    for (;;) {
        if (cancelled(token))
            return ECANCELED;

        int timeout = -1;
        if (deadline != 0) {
            int64_t left = deadline - monotonic_ms();
            if (left <= 0)
                return ETIMEDOUT;
            timeout = left < INT_MAX ? (int)left : INT_MAX;
        }
        if (token) {
            int pause = cancellation_pause(started);
            if (timeout < 0 || timeout > pause)
                timeout = pause;
        }

        int ready = poll(&poller, 1, timeout);
        if (ready > 0)
            return 0;
        if (ready < 0 && errno != EINTR)
            return errno;
    }
}

static int64_t deadline_after(uint32_t seconds)
{
    return seconds ? monotonic_ms() + (int64_t)seconds * 1000 : 0;
}

static int connect_local(int fd, const struct sockaddr_un *address,
                         socklen_t address_length, uint32_t seconds, uint64_t token)
{
    int64_t deadline = deadline_after(seconds);
    for (;;) {
        if (cancelled(token))
            return ECANCELED;
        if (connect(fd, (const struct sockaddr *)address, address_length) == 0)
            return 0;
        if (errno == EISCONN)
            return 0;
        if (errno != EAGAIN && errno != EINPROGRESS && errno != EINTR && errno != EALREADY)
            return errno;

        int code = wait_socket(fd, POLLOUT, deadline, token);
        if (code != 0)
            return code;
        socklen_t size = sizeof(code);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &code, &size) != 0)
            return errno;
        if (code != 0)
            return code;
        struct sockaddr_un peer;
        size = sizeof(peer);
        if (getpeername(fd, (struct sockaddr *)&peer, &size) == 0)
            return 0;
        if (errno != ENOTCONN)
            return errno;
    }
}

static int send_request(int fd, const uint8_t *request, size_t length,
                        uint32_t seconds, uint64_t token)
{
    int64_t deadline = deadline_after(seconds);
    while (length > 0) {
        int code = wait_socket(fd, POLLOUT, deadline, token);
        if (code != 0)
            return code;

        ssize_t count = send(fd, request, length, MSG_NOSIGNAL);
        if (count < 0) {
            if (errno == EINTR || errno == EAGAIN)
                continue;
            return errno;
        }
        if (count == 0)
            return EPIPE;
        request += count;
        length -= (size_t)count;
        deadline = deadline_after(seconds);
    }
    return 0;
}

static int read_response(int fd, uint8_t *reply, size_t limit, size_t *written,
                         uint32_t seconds, uint64_t token)
{
    *written = 0;
    int64_t deadline = deadline_after(seconds);
    for (;;) {
        int code = wait_socket(fd, POLLIN, deadline, token);
        if (code != 0)
            return code;

        uint8_t extra;
        size_t remaining = limit - *written;
        void *target = remaining ? reply + *written : &extra;
        ssize_t count = recv(fd, target, remaining ? remaining : 1, 0);
        if (count < 0) {
            if (errno == EINTR || errno == EAGAIN)
                continue;
            return errno;
        }
        if (count == 0)
            return 0;
        if (remaining == 0)
            return EMSGSIZE;
        *written += (size_t)count;
        deadline = deadline_after(seconds);
    }
}

int sinty_unix_exchange(const char *path, const uint8_t *request, size_t length,
                        uint8_t *reply, size_t limit, size_t *written,
                        uint32_t seconds, uint64_t token)
{
    struct sockaddr_un address = { .sun_family = AF_UNIX };
    size_t path_length = strlen(path);
    if (path_length >= sizeof(address.sun_path))
        return ENAMETOOLONG;
    memcpy(address.sun_path, path, path_length + 1);

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return errno;

    socklen_t address_length = offsetof(struct sockaddr_un, sun_path) + path_length + 1;
    int code = connect_local(fd, &address, address_length, seconds, token);
    if (code == 0)
        code = send_request(fd, request, length, seconds, token);
    if (code == 0)
        code = read_response(fd, reply, limit, written, seconds, token);
    close(fd);
    return code;
}
