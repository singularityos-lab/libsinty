#include "registry.h"
#include "singularity-brightness-unstable-v1-client-protocol.h"

extern void sinty_brightness_reset(void);

static void
reset(void *data, struct zsingularity_brightness_manager_v1 *manager)
{
    (void)data;
    (void)manager;
    sinty_brightness_reset();
}

static const struct zsingularity_brightness_manager_v1_listener listener = {
    .reset = reset,
};

void *
sinty_brightness_bind(void)
{
    struct zsingularity_brightness_manager_v1 *manager =
        sinty_wayland_bind_manager(&zsingularity_brightness_manager_v1_interface, 1);
    if (manager)
        zsingularity_brightness_manager_v1_add_listener(manager, &listener, NULL);
    return manager;
}

void
sinty_brightness_apply(struct zsingularity_brightness_manager_v1 *manager,
    struct wl_output *output, uint32_t level)
{
    if (!output)
        return;
    zsingularity_brightness_manager_v1_set_brightness(manager, output, level);
    sinty_wayland_flush();
}
