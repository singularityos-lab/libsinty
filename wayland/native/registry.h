#pragma once

#include <stdint.h>
#include <wayland-client.h>

void *sinty_wayland_bind_manager(const struct wl_interface *interface, uint32_t max_version);
void sinty_wayland_flush(void);
