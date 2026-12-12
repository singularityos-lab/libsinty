#pragma once

#include <sit/sit.h>
#include <stdint.h>
#include <wayland-client.h>

void *sinty_wayland_bind_manager(SitDisplay *display,
    const struct wl_interface *interface, uint32_t max_version);
void sinty_wayland_flush(SitDisplay *display);
