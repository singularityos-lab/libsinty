#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/socket.h>
#include <unistd.h>

int32_t sinty_exchange_pair(int32_t *reader, int32_t *writer) {
    int ends[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends) != 0) return errno;
    fcntl(ends[0], F_SETFL, fcntl(ends[0], F_GETFL) | O_NONBLOCK);
    shutdown(ends[0], SHUT_WR);
    shutdown(ends[1], SHUT_RD);
    *reader = ends[0];
    *writer = ends[1];
    return 0;
}

int32_t sinty_exchange_write(int32_t writer, const uint8_t *data, uint64_t size) {
    while (size > 0) {
        ssize_t sent = send(writer, data, size, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR) continue;
            return errno;
        }
        data += sent;
        size -= (uint64_t)sent;
    }
    return 0;
}

void sinty_exchange_close(int32_t end) { close(end); }
