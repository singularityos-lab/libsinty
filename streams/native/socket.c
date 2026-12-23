#define _GNU_SOURCE
#include "stream.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

typedef struct {
    int count;
    int code;
    char message[256];
    struct {
        struct sockaddr_storage address;
        socklen_t length;
    } found[16];
} addresses;

static addresses *list_of(uint64_t handle) { return (addresses *)(uintptr_t)handle; }

uint64_t sinty_addresses_resolve(const fdn_string *host, uint16_t port) {
    addresses *made = calloc(1, sizeof *made);
    char *name = sinty_streams_text(host);
    if (made == NULL || name == NULL) {
        free(made);
        free(name);
        return 0;
    }
    char service[8];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *found = NULL;
    int status = getaddrinfo(name, service, &hints, &found);
    if (status != 0) {
        made->code = status == EAI_AGAIN ? 2 : 1;
        snprintf(made->message, sizeof made->message, "Error resolving \xe2\x80\x9c%.150s\xe2\x80\x9d: %s", name,
                 gai_strerror(status));
    }
    for (const struct addrinfo *each = found; each != NULL && made->count < 16; each = each->ai_next) {
        memcpy(&made->found[made->count].address, each->ai_addr, each->ai_addrlen);
        made->found[made->count++].length = each->ai_addrlen;
    }
    if (found != NULL) {
        freeaddrinfo(found);
    }
    free(name);
    return (uint64_t)(uintptr_t)made;
}

uint64_t sinty_addresses_unix(const fdn_string *path, int32_t abstract) {
    addresses *made = calloc(1, sizeof *made);
    if (made == NULL) {
        return 0;
    }
    struct sockaddr_un *target = (struct sockaddr_un *)&made->found[0].address;
    if (path->length + 1 > sizeof target->sun_path) {
        made->code = 1;
        snprintf(made->message, sizeof made->message, "%s", "Unix socket path is too long");
        return (uint64_t)(uintptr_t)made;
    }
    target->sun_family = AF_UNIX;
    memcpy(target->sun_path + (abstract ? 1 : 0), path->data != NULL ? path->data : "", path->length);
    made->found[0].length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + path->length + 1);
    made->count = 1;
    return (uint64_t)(uintptr_t)made;
}

uint64_t sinty_addresses_inet(const fdn_string *address, uint16_t port) {
    addresses *made = calloc(1, sizeof *made);
    char *name = sinty_streams_text(address);
    if (made == NULL || name == NULL) {
        free(made);
        free(name);
        return 0;
    }
    struct sockaddr_in *four = (struct sockaddr_in *)&made->found[0].address;
    struct sockaddr_in6 *six = (struct sockaddr_in6 *)&made->found[0].address;
    if (name[0] == '\0' || strcmp(name, "::") == 0) {
        six->sin6_family = AF_INET6;
        six->sin6_addr = in6addr_any;
        six->sin6_port = htons(port);
        made->found[0].length = sizeof *six;
    } else if (inet_pton(AF_INET, name, &four->sin_addr) == 1) {
        four->sin_family = AF_INET;
        four->sin_port = htons(port);
        made->found[0].length = sizeof *four;
    } else if (inet_pton(AF_INET6, name, &six->sin6_addr) == 1) {
        six->sin6_family = AF_INET6;
        six->sin6_port = htons(port);
        made->found[0].length = sizeof *six;
    } else {
        made->code = 1;
        snprintf(made->message, sizeof made->message, "The address \xe2\x80\x9c%.150s\xe2\x80\x9d is not valid", name);
    }
    made->count = made->code == 0;
    free(name);
    return (uint64_t)(uintptr_t)made;
}

void sinty_addresses_free(uint64_t handle) { free(list_of(handle)); }

int32_t sinty_addresses_count(uint64_t handle) { return handle != 0 ? list_of(handle)->count : 0; }

int32_t sinty_addresses_code(uint64_t handle) { return handle != 0 ? list_of(handle)->code : 1; }

void sinty_addresses_message(uint64_t handle, fdn_string *result) {
    const char *message = handle != 0 ? list_of(handle)->message : "Out of memory";
    sinty_streams_give(result, message, strlen(message));
}

int32_t sinty_addresses_connect(uint64_t handle, int32_t index, int32_t *fd) {
    const struct sockaddr *target = (const struct sockaddr *)&list_of(handle)->found[index].address;
    *fd = socket(target->sa_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (*fd < 0) {
        return errno;
    }
    int one = 1;
    if (target->sa_family != AF_UNIX) {
        setsockopt(*fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);
        setsockopt(*fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    }
    if (connect(*fd, target, list_of(handle)->found[index].length) == 0) {
        return 0;
    }
    if (errno == EINPROGRESS || errno == EAGAIN) {
        return EINPROGRESS;
    }
    int bad = errno;
    close(*fd);
    *fd = -1;
    return bad;
}

int32_t sinty_socket_result(int32_t fd) {
    int bad = 0;
    socklen_t size = sizeof bad;
    return getsockopt(fd, SOL_SOCKET, SO_ERROR, &bad, &size) == 0 ? bad : errno;
}

int32_t sinty_addresses_listen(uint64_t handle, int32_t *code) {
    const struct sockaddr *target = (const struct sockaddr *)&list_of(handle)->found[0].address;
    int fd = socket(target->sa_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    int one = 1;
    int zero = 0;
    *code = 0;
    if (fd < 0) {
        *code = errno;
        return -1;
    }
    if (target->sa_family != AF_UNIX) {
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    }
    if (target->sa_family == AF_INET6) {
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);
    }
    if (bind(fd, target, list_of(handle)->found[0].length) != 0 || listen(fd, 10) != 0) {
        *code = errno;
        close(fd);
        return -1;
    }
    return fd;
}

int32_t sinty_socket_accept(int32_t fd, int32_t *code) {
    int made = accept4(fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
    *code = made < 0 ? errno : 0;
    if (*code == EAGAIN || *code == EWOULDBLOCK || *code == EINTR || *code == ECONNABORTED) {
        *code = -1;
    }
    return made;
}

int32_t sinty_socket_port(int32_t fd, int32_t remote) {
    struct sockaddr_storage about = {0};
    socklen_t length = sizeof about;
    int status = remote ? getpeername(fd, (struct sockaddr *)&about, &length) : getsockname(fd, (struct sockaddr *)&about, &length);
    if (status != 0) {
        return 0;
    }
    if (about.ss_family == AF_INET) {
        return ntohs(((struct sockaddr_in *)&about)->sin_port);
    }
    return about.ss_family == AF_INET6 ? ntohs(((struct sockaddr_in6 *)&about)->sin6_port) : 0;
}

void sinty_socket_address(int32_t fd, int32_t remote, fdn_string *result) {
    struct sockaddr_storage about = {0};
    socklen_t length = sizeof about;
    char text[INET6_ADDRSTRLEN] = "";
    int status = remote ? getpeername(fd, (struct sockaddr *)&about, &length) : getsockname(fd, (struct sockaddr *)&about, &length);
    if (status == 0 && about.ss_family == AF_INET) {
        inet_ntop(AF_INET, &((struct sockaddr_in *)&about)->sin_addr, text, sizeof text);
    } else if (status == 0 && about.ss_family == AF_INET6) {
        const struct in6_addr *six = &((struct sockaddr_in6 *)&about)->sin6_addr;
        if (IN6_IS_ADDR_V4MAPPED(six)) {
            inet_ntop(AF_INET, six->s6_addr + 12, text, sizeof text);
        } else {
            inet_ntop(AF_INET6, six, text, sizeof text);
        }
    }
    sinty_streams_give(result, text, strlen(text));
}

int32_t sinty_socket_close(int32_t fd) { return close(fd); }

void sinty_error_text(int32_t code, fdn_string *result) {
    const char *text = strerror(code);
    sinty_streams_give(result, text, strlen(text));
}

static const char *kind_of(int32_t code) {
    switch (code) {
        case ENOENT:
        case ENXIO:
            return "NOT_FOUND";
        case EEXIST:
            return "EXISTS";
        case EISDIR:
            return "IS_DIRECTORY";
        case ENOTDIR:
            return "NOT_DIRECTORY";
        case ENOTEMPTY:
            return "NOT_EMPTY";
        case ENAMETOOLONG:
            return "FILENAME_TOO_LONG";
        case EINVAL:
            return "INVALID_ARGUMENT";
        case EACCES:
        case EPERM:
        case EROFS:
            return "PERMISSION_DENIED";
        case ENOSPC:
        case EDQUOT:
            return "NO_SPACE";
        case ENOSYS:
        case EOPNOTSUPP:
        case ESPIPE:
            return "NOT_SUPPORTED";
        case EBADF:
            return "CLOSED";
        case ECANCELED:
            return "CANCELLED";
        case ETIMEDOUT:
            return "TIMED_OUT";
        case EBUSY:
        case ETXTBSY:
            return "BUSY";
        case EAGAIN:
            return "WOULD_BLOCK";
        case EILSEQ:
            return "INVALID_DATA";
        case EADDRINUSE:
            return "ADDRESS_IN_USE";
        case EHOSTUNREACH:
            return "HOST_UNREACHABLE";
        case ENETUNREACH:
            return "NETWORK_UNREACHABLE";
        case ECONNREFUSED:
            return "CONNECTION_REFUSED";
        case EPIPE:
        case ECONNRESET:
            return "BROKEN_PIPE";
        case ENOTCONN:
            return "NOT_CONNECTED";
        default:
            return "FAILED";
    }
}

void sinty_error_code(int32_t code, fdn_string *result) {
    char name[64];
    snprintf(name, sizeof name, "%s%s", code == EPROTO ? "GLib.TlsError." : "GLib.IOError.",
             code == EPROTO ? "MISC" : kind_of(code));
    sinty_streams_give(result, name, strlen(name));
}
