#include "registry.h"
#include "singularity-motion-unstable-v1-client-protocol.h"


void *
sinty_wayland_motion_bind(void)
{
    return sinty_wayland_bind_manager(&zsingularity_motion_manager_v1_interface, 3);
}

int
sinty_wayland_motion_icon(struct zsingularity_motion_manager_v1 *manager,
        struct wl_surface *target, const char *app_id, int x, int y, int width, int height)
{
    if (!target)
        return 0;
    zsingularity_motion_manager_v1_set_icon_rect(manager, target, app_id, x, y, width, height);
    return 1;
}

void
sinty_wayland_motion_clear(struct zsingularity_motion_manager_v1 *manager,
        struct wl_surface *target)
{
    if (target)
        zsingularity_motion_manager_v1_clear_icon_rects(manager, target);
}

void
sinty_wayland_motion_launch(struct zsingularity_motion_manager_v1 *manager, const char *app_id)
{
    zsingularity_motion_manager_v1_launch(manager, app_id);
}

void
sinty_wayland_motion_fade(struct zsingularity_motion_manager_v1 *manager,
        uint32_t faded, uint32_t duration)
{
    zsingularity_motion_manager_v1_fade_windows(manager, faded, duration);
}
