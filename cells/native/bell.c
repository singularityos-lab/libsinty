#define _GNU_SOURCE

#include <errno.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

typedef struct {
    atomic_int owners;
    sem_t rings;
} sinty_bell;

void *sinty_cells_bell_new(void) {
    sinty_bell *bell = calloc(1, sizeof(*bell));
    if (bell == NULL)
        return NULL;
    atomic_init(&bell->owners, 1);
    if (sem_init(&bell->rings, 0, 0) != 0) {
        free(bell);
        return NULL;
    }
    return bell;
}

void *sinty_cells_bell_share(void *data) {
    sinty_bell *bell = data;
    atomic_fetch_add(&bell->owners, 1);
    return data;
}

void sinty_cells_bell_free(void *data) {
    sinty_bell *bell = data;
    if (atomic_fetch_sub(&bell->owners, 1) == 1) {
        sem_destroy(&bell->rings);
        free(bell);
    }
}

void sinty_cells_bell_ring(void *data) {
    sem_post(&((sinty_bell *) data)->rings);
}

int sinty_cells_bell_wait(void *data, int64_t milliseconds) {
    sinty_bell *bell = data;
    int result;
    if (milliseconds < 0) {
        do
            result = sem_wait(&bell->rings);
        while (result != 0 && errno == EINTR);
    } else {
        struct timespec until;
        clock_gettime(CLOCK_MONOTONIC, &until);
        until.tv_sec += milliseconds / 1000;
        until.tv_nsec += (milliseconds % 1000) * 1000000;
        if (until.tv_nsec >= 1000000000) {
            until.tv_sec += 1;
            until.tv_nsec -= 1000000000;
        }
        do
            result = sem_clockwait(&bell->rings, CLOCK_MONOTONIC, &until);
        while (result != 0 && errno == EINTR);
    }
    return result == 0;
}
