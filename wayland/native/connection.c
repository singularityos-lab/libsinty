#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "connection.h"

extern uint64_t sinty_wayland_display_address(void);
extern uint64_t sinty_wayland_seat_address(void);

struct wl_display *
sinty_wayland_display(void)
{
	return (struct wl_display *) (uintptr_t) sinty_wayland_display_address();
}

struct wl_seat *
sinty_wayland_seat(void)
{
	return (struct wl_seat *) (uintptr_t) sinty_wayland_seat_address();
}

uint32_t
sinty_wayland_now_ms(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint32_t) ((uint64_t) now.tv_sec * 1000u + (uint64_t) now.tv_nsec / 1000000u);
}

char *
sinty_wayland_strdup(const char *text)
{
	return text != NULL ? strdup(text) : NULL;
}
