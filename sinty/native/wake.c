#include <errno.h>
#include <poll.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/eventfd.h>
#include <unistd.h>

struct sinty_wake {
    int fd;
    atomic_uint references;
};

uint64_t sinty_wake_new(void)
{
    struct sinty_wake *wake = malloc(sizeof *wake);
    if (wake == NULL)
        return 0;
    wake->fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (wake->fd < 0) {
        free(wake);
        return 0;
    }
    atomic_init(&wake->references, 1);
    return (uint64_t)(uintptr_t)wake;
}

uint64_t sinty_wake_retain(uint64_t handle)
{
    struct sinty_wake *wake = (struct sinty_wake *)(uintptr_t)handle;
    if (wake != NULL)
        atomic_fetch_add_explicit(&wake->references, 1, memory_order_relaxed);
    return handle;
}

void sinty_wake_release(uint64_t handle)
{
    struct sinty_wake *wake = (struct sinty_wake *)(uintptr_t)handle;
    if (wake == NULL)
        return;
    if (atomic_fetch_sub_explicit(&wake->references, 1, memory_order_acq_rel) == 1) {
        close(wake->fd);
        free(wake);
    }
}

void sinty_wake_raise(uint64_t handle)
{
    struct sinty_wake *wake = (struct sinty_wake *)(uintptr_t)handle;
    uint64_t one = 1;
    if (wake != NULL)
        while (write(wake->fd, &one, sizeof one) < 0 && errno == EINTR)
            ;
}

int32_t sinty_wake_raised(uint64_t handle)
{
    struct sinty_wake *wake = (struct sinty_wake *)(uintptr_t)handle;
    struct pollfd wait = {.events = POLLIN};
    if (wake == NULL)
        return 0;
    wait.fd = wake->fd;
    return poll(&wait, 1, 0) > 0;
}

/* 1 when the socket has something to read, 0 after timeout_ms, 2 once the wake is raised, -1 on failure. */
int32_t sinty_wake_wait(uint64_t handle, int32_t socket, int32_t timeout_ms)
{
    struct sinty_wake *wake = (struct sinty_wake *)(uintptr_t)handle;
    struct pollfd wait[2] = {{.fd = socket, .events = POLLIN}, {.fd = wake != NULL ? wake->fd : -1, .events = POLLIN}};
    int ready;
    do {
        ready = poll(wait, 2, timeout_ms);
    } while (ready < 0 && errno == EINTR);
    if (ready < 0)
        return -1;
    if (wait[1].revents != 0)
        return 2;
    return wait[0].revents != 0 ? 1 : 0;
}
