#ifndef SINTY_WAYLAND_CONNECTION_H
#define SINTY_WAYLAND_CONNECTION_H

#include <stdint.h>
#include <wayland-client.h>

typedef void (*SintyDestroyFunc)(void *data);

struct wl_display *sinty_wayland_display(void);
struct wl_seat *sinty_wayland_seat(void);
uint32_t sinty_wayland_now_ms(void);
char *sinty_wayland_strdup(const char *text);

#endif
