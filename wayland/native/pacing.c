#include "registry.h"
#include "singularity-pacing-unstable-v1-client-protocol.h"

#ifdef SIT_WINDOWING_WAYLAND
#include <sit/display/wayland/sitwayland.h>
#endif

void *
sinty_wayland_pacing_bind(SitDisplay *display)
{
    return sinty_wayland_bind_manager(display, &zsingularity_pacing_manager_v1_interface, 1);
}

int
sinty_wayland_pacing_set(struct zsingularity_pacing_manager_v1 *manager,
        SitMonitor *monitor, uint32_t rate)
{
#ifdef SIT_WINDOWING_WAYLAND
    struct wl_output *output = sit_wayland_monitor_get_wl_output(monitor);
    if (!output)
        return 0;
    zsingularity_pacing_manager_v1_set_max_rate(manager, output, rate);
    return 1;
#else
    return 0;
#endif
}
