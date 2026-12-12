#include "registry.h"
#include "singularity-motion-unstable-v1-client-protocol.h"

#ifdef SIT_WINDOWING_WAYLAND
#include <sit/display/wayland/sitwayland.h>
#endif

void *
sinty_wayland_motion_bind(SitDisplay *display)
{
    return sinty_wayland_bind_manager(display, &zsingularity_motion_manager_v1_interface, 3);
}

static struct wl_surface *
motion_surface(SitSurface *surface)
{
#ifdef SIT_WINDOWING_WAYLAND
    if (SIT_IS_WAYLAND_SURFACE(surface))
        return sit_wayland_surface_get_wl_surface(SIT_WAYLAND_SURFACE(surface));
#endif
    return NULL;
}

int
sinty_wayland_motion_icon(struct zsingularity_motion_manager_v1 *manager,
        SitSurface *surface, const char *app_id, int x, int y, int width, int height)
{
    struct wl_surface *target = motion_surface(surface);
    if (!target)
        return 0;
    zsingularity_motion_manager_v1_set_icon_rect(manager, target, app_id, x, y, width, height);
    return 1;
}

void
sinty_wayland_motion_clear(struct zsingularity_motion_manager_v1 *manager,
        SitSurface *surface)
{
    struct wl_surface *target = motion_surface(surface);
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
