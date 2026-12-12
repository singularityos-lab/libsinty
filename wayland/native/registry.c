#include "registry.h"

#ifdef SIT_WINDOWING_WAYLAND
#include <sit/display/wayland/sitwayland.h>
#include <string.h>

struct manager_lookup {
    const struct wl_interface *interface;
    uint32_t version;
    struct wl_proxy *proxy;
};

static void
bind_global(void *data, struct wl_registry *registry, uint32_t name,
        const char *interface, uint32_t version)
{
    struct manager_lookup *lookup = data;
    if (lookup->proxy || strcmp(interface, lookup->interface->name) != 0)
        return;

    lookup->proxy = wl_registry_bind(registry, name, lookup->interface,
        MIN(version, lookup->version));
}

static void
remove_global(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener lookup_listener = {
    .global = bind_global,
    .global_remove = remove_global,
};
#endif

void *
sinty_wayland_bind_manager(SitDisplay *display, const struct wl_interface *interface,
        uint32_t max_version)
{
#ifdef SIT_WINDOWING_WAYLAND
    if (!SIT_IS_WAYLAND_DISPLAY(display))
        return NULL;

    struct wl_display *connection = sit_wayland_display_get_wl_display(
        SIT_WAYLAND_DISPLAY(display));
    struct wl_event_queue *queue = wl_display_create_queue(connection);
    if (!queue)
        return NULL;

    struct manager_lookup lookup = {interface, max_version, NULL};
    struct wl_registry *registry = wl_display_get_registry(connection);
    if (registry) {
        wl_proxy_set_queue((struct wl_proxy *)registry, queue);
        wl_registry_add_listener(registry, &lookup_listener, &lookup);
        int status = wl_display_roundtrip_queue(connection, queue);
        if (lookup.proxy) {
            if (status < 0) {
                wl_proxy_destroy(lookup.proxy);
                lookup.proxy = NULL;
            } else {
                wl_proxy_set_queue(lookup.proxy, NULL);
            }
        }
        wl_registry_destroy(registry);
    }
    wl_event_queue_destroy(queue);
    return lookup.proxy;
#else
    return NULL;
#endif
}

void
sinty_wayland_flush(SitDisplay *display)
{
#ifdef SIT_WINDOWING_WAYLAND
    if (SIT_IS_WAYLAND_DISPLAY(display))
        wl_display_flush(sit_wayland_display_get_wl_display(SIT_WAYLAND_DISPLAY(display)));
#endif
}
