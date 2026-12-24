#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct {
    atomic_int_least64_t owners;
    atomic_int_least64_t handles;
} sinty_count;

uint64_t sinty_cells_count_new(void) {
    sinty_count *count = malloc(sizeof(*count));
    if (count == NULL)
        return 0;
    atomic_init(&count->owners, 1);
    atomic_init(&count->handles, 1);
    return (uint64_t) (uintptr_t) count;
}

uint64_t sinty_cells_count_share(uint64_t handle) {
    sinty_count *count = (sinty_count *) (uintptr_t) handle;
    atomic_fetch_add_explicit(&count->handles, 1, memory_order_relaxed);
    return handle;
}

void sinty_cells_count_free(uint64_t handle) {
    sinty_count *count = (sinty_count *) (uintptr_t) handle;
    if (atomic_fetch_sub_explicit(&count->handles, 1, memory_order_acq_rel) == 1)
        free(count);
}

void sinty_cells_count_enter(uint64_t handle) {
    sinty_count *count = (sinty_count *) (uintptr_t) handle;
    atomic_fetch_add_explicit(&count->owners, 1, memory_order_relaxed);
}

int32_t sinty_cells_count_leave(uint64_t handle) {
    sinty_count *count = (sinty_count *) (uintptr_t) handle;
    return atomic_fetch_sub_explicit(&count->owners, 1, memory_order_acq_rel) == 1;
}

int32_t sinty_cells_count_join(uint64_t handle) {
    sinty_count *count = (sinty_count *) (uintptr_t) handle;
    int_least64_t owners = atomic_load_explicit(&count->owners, memory_order_relaxed);
    while (owners > 0) {
        if (atomic_compare_exchange_weak_explicit(&count->owners, &owners, owners + 1, memory_order_acq_rel, memory_order_relaxed))
            return 1;
    }
    return 0;
}
