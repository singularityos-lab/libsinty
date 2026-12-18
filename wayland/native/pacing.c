#include "registry.h"
#include "singularity-pacing-unstable-v1-client-protocol.h"


void *
sinty_wayland_pacing_bind(void)
{
    return sinty_wayland_bind_manager(&zsingularity_pacing_manager_v1_interface, 1);
}

int
sinty_wayland_pacing_set(struct zsingularity_pacing_manager_v1 *manager,
        struct wl_output *output, uint32_t rate)
{
    if (!output)
        return 0;
    zsingularity_pacing_manager_v1_set_max_rate(manager, output, rate);
    return 1;
}
