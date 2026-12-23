#define _XOPEN_SOURCE 700

#include <pthread.h>
#include <stdint.h>

static pthread_mutex_t gate;
static int guarded;
static uint64_t issued;

void sinty_cells_use_threads(void) {
    if (guarded) {
        return;
    }
    pthread_mutexattr_t kind;
    pthread_mutexattr_init(&kind);
    pthread_mutexattr_settype(&kind, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&gate, &kind);
    pthread_mutexattr_destroy(&kind);
    guarded = 1;
}

void sinty_cells_enter(void) {
    if (guarded) {
        pthread_mutex_lock(&gate);
    }
}

void sinty_cells_leave(void) {
    if (guarded) {
        pthread_mutex_unlock(&gate);
    }
}

uint64_t sinty_cells_next_identity(void) {
    return __atomic_add_fetch(&issued, 1, __ATOMIC_RELAXED);
}
