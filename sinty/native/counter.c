#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>

struct sinty_counter {
    atomic_int value;
    atomic_uint references;
};

uint64_t sinty_counter_new(int32_t initial)
{
    struct sinty_counter *counter = malloc(sizeof *counter);
    if (counter == NULL)
        return 0;
    atomic_init(&counter->value, initial);
    atomic_init(&counter->references, 1);
    return (uint64_t)(uintptr_t)counter;
}

uint64_t sinty_counter_retain(uint64_t handle)
{
    struct sinty_counter *counter = (struct sinty_counter *)(uintptr_t)handle;
    if (counter != NULL)
        atomic_fetch_add_explicit(&counter->references, 1, memory_order_relaxed);
    return handle;
}

void sinty_counter_release(uint64_t handle)
{
    struct sinty_counter *counter = (struct sinty_counter *)(uintptr_t)handle;
    if (counter == NULL)
        return;
    if (atomic_fetch_sub_explicit(&counter->references, 1, memory_order_acq_rel) == 1)
        free(counter);
}

void sinty_counter_set(uint64_t handle, int32_t value)
{
    struct sinty_counter *counter = (struct sinty_counter *)(uintptr_t)handle;
    if (counter != NULL)
        atomic_store_explicit(&counter->value, value, memory_order_release);
}

int32_t sinty_counter_get(uint64_t handle)
{
    struct sinty_counter *counter = (struct sinty_counter *)(uintptr_t)handle;
    if (counter == NULL)
        return 0;
    return atomic_load_explicit(&counter->value, memory_order_acquire);
}
