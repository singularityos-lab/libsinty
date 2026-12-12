#include <sit/sit.h>
#include <sit/display/wayland/sitwayland.h>
#include "registry.h"
#include "singularity-brightness-unstable-v1-client-protocol.h"

extern void sinty_brightness_reset(void *screen);

static void
reset(void *screen, struct zsingularity_brightness_manager_v1 *manager)
{
    (void)manager;
    sinty_brightness_reset(screen);
}

static const struct zsingularity_brightness_manager_v1_listener listener = {
    .reset = reset,
};

void *
sinty_brightness_bind(SitDisplay *screen)
{
    struct zsingularity_brightness_manager_v1 *manager =
        sinty_wayland_bind_manager(screen,
            &zsingularity_brightness_manager_v1_interface, 1);
    if (manager)
        zsingularity_brightness_manager_v1_add_listener(manager, &listener, screen);
    return manager;
}

void
sinty_brightness_apply(SitDisplay *screen,
    struct zsingularity_brightness_manager_v1 *manager,
    SitMonitor *monitor, uint32_t level)
{
    struct wl_output *output = sit_wayland_monitor_get_wl_output(monitor);
    if (!output)
        return;
    zsingularity_brightness_manager_v1_set_brightness(manager, output, level);
    sinty_wayland_flush(screen);
}
