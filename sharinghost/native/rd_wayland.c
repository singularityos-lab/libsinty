#define _GNU_SOURCE
#include "rd_wayland.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#include <linux/input-event-codes.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "ext-data-control-v1-client-protocol.h"
#include "ext-image-capture-source-v1-client-protocol.h"
#include "ext-image-copy-capture-v1-client-protocol.h"
#include "rd_keymap.h"
#include "virtual-keyboard-unstable-v1-client-protocol.h"
#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"
#include "xdg-output-unstable-v1-client-protocol.h"

#define RD_POINTER_RESOLUTION 8
#define RD_MAX_EXTRA_KEYSYMS 24

typedef struct {
    RdDisplay *display;
    RdList mime_types;
} RdOffer;

typedef struct {
    RdDisplay *display;
    uint32_t global;
    struct wl_output *output;
    struct zxdg_output_v1 *xdg;
    char *name;
    char *description;
    char *make;
    char *model;
    int x;
    int y;
    int mode_width;
    int mode_height;
    int scale;
    int transform;
    int logical_x;
    int logical_y;
    int logical_width;
    int logical_height;
    bool has_logical;
    bool ready;
} RdOutput;

typedef struct {
    RdScreen *screen;
    RdOutput *output;
    struct ext_image_capture_source_v1 *source;
    struct ext_image_copy_capture_session_v1 *session;
    struct ext_image_copy_capture_frame_v1 *frame;
    struct wl_buffer *buffer;
    uint8_t *pixels;
    size_t size;
    int stride;
    int width;
    int height;
    int pending_width;
    int pending_height;
    uint32_t shm_format;
    bool shm_format_ok;
    bool need_full_damage;
    bool has_frame;
    RdInts damage;
    int ox;
    int oy;
} RdCapture;

struct _RdScreen {
    RdDisplay *display;
    char *output_name;
    bool paint_cursor;
    RdList captures;
    uint8_t *canvas;
    int width;
    int height;
    double scale;
    int min_x;
    int min_y;
    RdInts damage;
    RdFrameFunc frame_func;
    void *frame_data;
    RdStoppedFunc stopped_func;
    void *stopped_data;
    bool stopped_waits;
    bool stopped;
    int busy;
    bool dead;
};

typedef struct {
    xkb_keycode_t keycode;
    bool override;
} RdPressed;

struct _RdDisplay {
    struct wl_display *wl;
    struct wl_registry *registry;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_keyboard *wl_keyboard;
    RdList outputs;
    RdList screens;
    struct zxdg_output_manager_v1 *xdg_manager;
    struct ext_output_image_capture_source_manager_v1 *source_manager;
    struct ext_image_copy_capture_manager_v1 *copy_manager;
    struct zwlr_virtual_pointer_manager_v1 *pointer_manager;
    struct zwp_virtual_keyboard_manager_v1 *keyboard_manager;
    struct ext_data_control_manager_v1 *data_manager;
    RdIdleFunc idle_func;
    void *idle_data;
    bool broken;
    RdOutputsFunc outputs_func;
    void *outputs_data;

    struct zwlr_virtual_pointer_v1 *pointer;
    struct zwp_virtual_keyboard_v1 *keyboard;
    struct xkb_context *xkb;
    char *base_text;
    struct xkb_keymap *base_keymap;
    char *sent_text;
    struct xkb_keymap *keymap;
    struct xkb_state *state;
    xkb_keysym_t extra[RD_MAX_EXTRA_KEYSYMS];
    int n_extra;
    RdMap pressed_syms;
    RdMap pressed_codes;
    RdMap pressed_buttons;

    struct ext_data_control_device_v1 *data_device;
    struct ext_data_control_offer_v1 *selection;
    struct ext_data_control_source_v1 *own_source;
    RdClipboardFunc clipboard_func;
    void *clipboard_data;
    RdSendFunc send_func;
    void *send_data;
    char *own_text;
};

static uint32_t
now_ms (void)
{
    struct timespec now;
    clock_gettime (CLOCK_MONOTONIC, &now);
    return (uint32_t) (now.tv_sec * 1000 + now.tv_nsec / 1000000);
}

static void
flush (RdDisplay *d)
{
    if (d->wl != NULL && !d->broken)
        wl_display_flush (d->wl);
}

static void screen_output_changed (RdScreen *s, RdOutput *output);
static void screen_output_removed (RdScreen *s, RdOutput *output);

static void
notify_outputs (RdDisplay *d)
{
    if (d->outputs_func != NULL)
        d->outputs_func (d->outputs_data);
}

static void
output_logical (RdOutput *o, int *x, int *y, int *w, int *h)
{
    if (o->has_logical && o->logical_width > 0 && o->logical_height > 0) {
        *x = o->logical_x;
        *y = o->logical_y;
        *w = o->logical_width;
        *h = o->logical_height;
        return;
    }
    int pw = o->mode_width;
    int ph = o->mode_height;
    if (o->transform % 2 == 1) {
        pw = o->mode_height;
        ph = o->mode_width;
    }
    int scale = RD_MAX (o->scale, 1);
    *x = o->x;
    *y = o->y;
    *w = pw / scale;
    *h = ph / scale;
}

static void
output_pixels (RdOutput *o, int *w, int *h)
{
    *w = o->transform % 2 == 1 ? o->mode_height : o->mode_width;
    *h = o->transform % 2 == 1 ? o->mode_width : o->mode_height;
}

static void
output_geometry (void *data, struct wl_output *output, int32_t x, int32_t y, int32_t pw, int32_t ph,
                 int32_t subpixel, const char *make, const char *model, int32_t transform)
{
    (void) output;
    (void) pw;
    (void) ph;
    (void) subpixel;
    RdOutput *o = data;
    o->x = x;
    o->y = y;
    o->transform = transform;
    free (o->make);
    free (o->model);
    o->make = rd_strdup (make);
    o->model = rd_strdup (model);
}

static void
output_mode (void *data, struct wl_output *output, uint32_t flags, int32_t width, int32_t height, int32_t refresh)
{
    (void) output;
    (void) refresh;
    RdOutput *o = data;
    if (flags & WL_OUTPUT_MODE_CURRENT) {
        o->mode_width = width;
        o->mode_height = height;
    }
}

static void
output_done (void *data, struct wl_output *output)
{
    (void) output;
    RdOutput *o = data;
    RdDisplay *d = o->display;
    o->ready = true;
    for (unsigned i = d->screens.len; i > 0; i--)
        screen_output_changed (d->screens.items[i - 1], o);
    notify_outputs (d);
}

static void
output_scale (void *data, struct wl_output *output, int32_t factor)
{
    (void) output;
    RdOutput *o = data;
    o->scale = factor;
}

static void
output_name (void *data, struct wl_output *output, const char *name)
{
    (void) output;
    RdOutput *o = data;
    free (o->name);
    o->name = rd_strdup (name);
}

static void
output_description (void *data, struct wl_output *output, const char *description)
{
    (void) output;
    RdOutput *o = data;
    free (o->description);
    o->description = rd_strdup (description);
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description,
};

static void
xdg_logical_position (void *data, struct zxdg_output_v1 *xdg, int32_t x, int32_t y)
{
    (void) xdg;
    RdOutput *o = data;
    o->logical_x = x;
    o->logical_y = y;
    o->has_logical = true;
}

static void
xdg_logical_size (void *data, struct zxdg_output_v1 *xdg, int32_t width, int32_t height)
{
    (void) xdg;
    RdOutput *o = data;
    o->logical_width = width;
    o->logical_height = height;
    o->has_logical = true;
}

static void
xdg_done (void *data, struct zxdg_output_v1 *xdg)
{
    (void) data;
    (void) xdg;
}

static void
xdg_name (void *data, struct zxdg_output_v1 *xdg, const char *name)
{
    (void) xdg;
    RdOutput *o = data;
    if (o->name == NULL)
        o->name = rd_strdup (name);
}

static void
xdg_description (void *data, struct zxdg_output_v1 *xdg, const char *description)
{
    (void) xdg;
    RdOutput *o = data;
    if (o->description == NULL)
        o->description = rd_strdup (description);
}

static const struct zxdg_output_v1_listener xdg_listener = {
    .logical_position = xdg_logical_position,
    .logical_size = xdg_logical_size,
    .done = xdg_done,
    .name = xdg_name,
    .description = xdg_description,
};

static void
output_bind_xdg (RdDisplay *d, RdOutput *o)
{
    if (d->xdg_manager == NULL || o->xdg != NULL)
        return;
    o->xdg = zxdg_output_manager_v1_get_xdg_output (d->xdg_manager, o->output);
    zxdg_output_v1_add_listener (o->xdg, &xdg_listener, o);
}

static void
output_free (RdOutput *o)
{
    if (o->xdg != NULL)
        zxdg_output_v1_destroy (o->xdg);
    if (o->output != NULL)
        wl_output_destroy (o->output);
    free (o->name);
    free (o->description);
    free (o->make);
    free (o->model);
    free (o);
}

static RdOutput *
find_output (RdDisplay *d, const char *name)
{
    for (unsigned i = 0; i < d->outputs.len; i++) {
        RdOutput *o = d->outputs.items[i];
        if (o->ready && o->name != NULL && rd_same (o->name, name))
            return o;
    }
    return NULL;
}

static void keyboard_keymap (void *data, struct wl_keyboard *keyboard, uint32_t format, int32_t fd, uint32_t size);
static void adopt_keymap (RdDisplay *d, char *text);

static void
keyboard_enter (void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface,
                struct wl_array *keys)
{
    (void) data;
    (void) keyboard;
    (void) serial;
    (void) surface;
    (void) keys;
}

static void
keyboard_leave (void *data, struct wl_keyboard *keyboard, uint32_t serial, struct wl_surface *surface)
{
    (void) data;
    (void) keyboard;
    (void) serial;
    (void) surface;
}

static void
keyboard_key (void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t time, uint32_t key, uint32_t state)
{
    (void) data;
    (void) keyboard;
    (void) serial;
    (void) time;
    (void) key;
    (void) state;
}

static void
keyboard_modifiers (void *data, struct wl_keyboard *keyboard, uint32_t serial, uint32_t depressed, uint32_t latched,
                    uint32_t locked, uint32_t group)
{
    (void) data;
    (void) keyboard;
    (void) serial;
    (void) depressed;
    (void) latched;
    (void) locked;
    (void) group;
}

static void
keyboard_repeat (void *data, struct wl_keyboard *keyboard, int32_t rate, int32_t delay)
{
    (void) data;
    (void) keyboard;
    (void) rate;
    (void) delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat,
};

static void
seat_capabilities (void *data, struct wl_seat *seat, uint32_t caps)
{
    RdDisplay *d = data;
    if ((caps & WL_SEAT_CAPABILITY_KEYBOARD) && d->wl_keyboard == NULL) {
        d->wl_keyboard = wl_seat_get_keyboard (seat);
        wl_keyboard_add_listener (d->wl_keyboard, &keyboard_listener, d);
    } else if (!(caps & WL_SEAT_CAPABILITY_KEYBOARD) && d->wl_keyboard != NULL) {
        wl_keyboard_release (d->wl_keyboard);
        d->wl_keyboard = NULL;
    }
}

static void
seat_name (void *data, struct wl_seat *seat, const char *name)
{
    (void) data;
    (void) seat;
    (void) name;
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name = seat_name,
};

static void
registry_global (void *data, struct wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
{
    RdDisplay *d = data;

    if (strcmp (interface, wl_shm_interface.name) == 0 && d->shm == NULL) {
        d->shm = wl_registry_bind (registry, name, &wl_shm_interface, 1);
    } else if (strcmp (interface, wl_seat_interface.name) == 0 && d->seat == NULL) {
        d->seat = wl_registry_bind (registry, name, &wl_seat_interface, RD_MIN (version, 5));
        wl_seat_add_listener (d->seat, &seat_listener, d);
    } else if (strcmp (interface, wl_output_interface.name) == 0) {
        RdOutput *o = rd_new (RdOutput, 1);
        o->display = d;
        o->global = name;
        o->scale = 1;
        o->output = wl_registry_bind (registry, name, &wl_output_interface, RD_MIN (version, 4));
        wl_output_add_listener (o->output, &output_listener, o);
        rd_list_add (&d->outputs, o);
        output_bind_xdg (d, o);
    } else if (strcmp (interface, zxdg_output_manager_v1_interface.name) == 0) {
        d->xdg_manager = wl_registry_bind (registry, name, &zxdg_output_manager_v1_interface, RD_MIN (version, 3));
        for (unsigned i = 0; i < d->outputs.len; i++)
            output_bind_xdg (d, d->outputs.items[i]);
    } else if (strcmp (interface, ext_output_image_capture_source_manager_v1_interface.name) == 0) {
        d->source_manager = wl_registry_bind (registry, name, &ext_output_image_capture_source_manager_v1_interface, 1);
    } else if (strcmp (interface, ext_image_copy_capture_manager_v1_interface.name) == 0) {
        d->copy_manager = wl_registry_bind (registry, name, &ext_image_copy_capture_manager_v1_interface, 1);
    } else if (strcmp (interface, zwlr_virtual_pointer_manager_v1_interface.name) == 0) {
        d->pointer_manager = wl_registry_bind (registry, name, &zwlr_virtual_pointer_manager_v1_interface,
                                               RD_MIN (version, 2));
    } else if (strcmp (interface, zwp_virtual_keyboard_manager_v1_interface.name) == 0) {
        d->keyboard_manager = wl_registry_bind (registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
    } else if (strcmp (interface, ext_data_control_manager_v1_interface.name) == 0) {
        d->data_manager = wl_registry_bind (registry, name, &ext_data_control_manager_v1_interface, 1);
    }
}

static void
registry_global_remove (void *data, struct wl_registry *registry, uint32_t name)
{
    (void) registry;
    RdDisplay *d = data;
    for (unsigned i = 0; i < d->outputs.len; i++) {
        RdOutput *o = d->outputs.items[i];
        if (o->global != name)
            continue;
        for (unsigned j = d->screens.len; j > 0; j--)
            screen_output_removed (d->screens.items[j - 1], o);
        rd_list_remove_at (&d->outputs, i);
        output_free (o);
        notify_outputs (d);
        return;
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

static void screen_emit_stopped (RdScreen *s);

bool
rd_display_ready (RdDisplay *d, unsigned condition)
{
    if (d->broken)
        return false;
    if ((condition & (POLLERR | POLLHUP)) != 0 || wl_display_dispatch (d->wl) < 0) {
        rd_log ("rd_wayland: lost the compositor connection");
        d->broken = true;
        for (unsigned i = d->screens.len; i > 0; i--)
            screen_emit_stopped (d->screens.items[i - 1]);
        return false;
    }
    flush (d);
    return true;
}

static void setup_input (RdDisplay *d);
static void setup_clipboard (RdDisplay *d);

RdDisplay *
rd_display_new (void)
{
    RdDisplay *d = rd_new (RdDisplay, 1);

    d->wl = wl_display_connect (NULL);
    if (d->wl == NULL) {
        free (d);
        return NULL;
    }
    d->xkb = xkb_context_new (XKB_CONTEXT_NO_FLAGS);
    d->registry = wl_display_get_registry (d->wl);
    wl_registry_add_listener (d->registry, &registry_listener, d);
    wl_display_roundtrip (d->wl);
    wl_display_roundtrip (d->wl);

    setup_input (d);
    setup_clipboard (d);
    wl_display_roundtrip (d->wl);
    wl_display_roundtrip (d->wl);
    if (d->keyboard != NULL && d->keymap == NULL) {
        rd_log ("rd_wayland: the compositor sent no keymap, using the default one");
        struct xkb_rule_names names = { 0 };
        struct xkb_keymap *fallback = xkb_keymap_new_from_names (d->xkb, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        if (fallback != NULL) {
            char *raw = xkb_keymap_get_as_string (fallback, XKB_KEYMAP_FORMAT_TEXT_V1);
            adopt_keymap (d, rd_strdup (raw));
            free (raw);
            xkb_keymap_unref (fallback);
        }
    }

    return d;
}

int
rd_display_fd (RdDisplay *d)
{
    return wl_display_get_fd (d->wl);
}

void
rd_display_on_idle (RdDisplay *d, RdIdleFunc func, void *user_data)
{
    d->idle_func = func;
    d->idle_data = user_data;
}

bool
rd_display_can_capture (RdDisplay *d)
{
    return d != NULL && !d->broken && d->shm != NULL && d->outputs.len > 0 && d->source_manager != NULL &&
           d->copy_manager != NULL;
}

bool
rd_display_can_inject (RdDisplay *d)
{
    return d != NULL && !d->broken && d->pointer != NULL && d->keyboard != NULL && d->keymap != NULL;
}

bool
rd_display_can_clipboard (RdDisplay *d)
{
    return d != NULL && !d->broken && d->data_device != NULL;
}

char **
rd_display_get_outputs (RdDisplay *d)
{
    RdList list = { 0 };
    for (unsigned i = 0; d != NULL && i < d->outputs.len; i++) {
        RdOutput *o = d->outputs.items[i];
        if (o->ready && o->name != NULL)
            rd_list_add (&list, rd_strdup (o->name));
    }
    rd_list_add (&list, NULL);
    return (char **) list.items;
}

bool
rd_display_get_output_info (RdDisplay *d, const char *name, char **description, int *x, int *y, int *width,
                            int *height, double *scale)
{
    RdOutput *o = find_output (d, name);
    *description = NULL;
    *x = *y = *width = *height = 0;
    *scale = 1;
    if (o == NULL)
        return false;
    output_logical (o, x, y, width, height);
    int pw, ph;
    output_pixels (o, &pw, &ph);
    *scale = *width > 0 ? (double) pw / *width : 1;
    if (o->description != NULL && o->description[0] != '\0')
        *description = rd_strdup (o->description);
    else if (o->make != NULL && o->model != NULL)
{
        RdBytes both = { 0 };
        rd_bytes_text (&both, o->make);
        rd_bytes_text (&both, " ");
        rd_bytes_text (&both, o->model);
        *description = rd_bytes_take_text (&both);
    }
    else
        *description = rd_strdup (o->name);
    return true;
}

void
rd_display_watch_outputs (RdDisplay *d, RdOutputsFunc func, void *user_data)
{
    d->outputs_func = func;
    d->outputs_data = user_data;
}

static void
destroy_buffer (RdCapture *c)
{
    if (c->buffer != NULL) {
        wl_buffer_destroy (c->buffer);
        c->buffer = NULL;
    }
    if (c->pixels != NULL) {
        munmap (c->pixels, c->size);
        c->pixels = NULL;
    }
    c->size = 0;
}

static bool
create_buffer (RdCapture *c)
{
    RdDisplay *d = c->screen->display;
    destroy_buffer (c);
    c->width = c->pending_width;
    c->height = c->pending_height;
    c->stride = c->width * 4;
    c->size = (size_t) c->stride * c->height;
    c->has_frame = false;
    if (c->size == 0)
        return false;

    int fd = memfd_create ("singularity-remote-desktop", MFD_CLOEXEC);
    if (fd < 0 || ftruncate (fd, (off_t) c->size) < 0) {
        if (fd >= 0)
            close (fd);
        return false;
    }
    c->pixels = mmap (NULL, c->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (c->pixels == MAP_FAILED) {
        c->pixels = NULL;
        close (fd);
        return false;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool (d->shm, fd, (int32_t) c->size);
    c->buffer = wl_shm_pool_create_buffer (pool, 0, c->width, c->height, c->stride, c->shm_format);
    wl_shm_pool_destroy (pool);
    close (fd);
    c->need_full_damage = true;
    return c->buffer != NULL;
}

static void
capture_stop (RdCapture *c)
{
    if (c->frame != NULL) {
        ext_image_copy_capture_frame_v1_destroy (c->frame);
        c->frame = NULL;
    }
    if (c->session != NULL) {
        ext_image_copy_capture_session_v1_destroy (c->session);
        c->session = NULL;
    }
    if (c->source != NULL) {
        ext_image_capture_source_v1_destroy (c->source);
        c->source = NULL;
    }
    destroy_buffer (c);
}

static void
capture_free (RdCapture *c)
{
    capture_stop (c);
    rd_ints_clear (&c->damage);
    free (c);
}

static void
screen_emit_stopped_now (RdScreen *s)
{
    if (s->stopped_func != NULL)
        s->stopped_func (s->stopped_data);
}

static void
screen_stopped_idle (RdScreen *s)
{
    s->stopped_waits = false;
    s->busy++;
    screen_emit_stopped_now (s);
    s->busy--;
    if (s->dead && s->busy == 0)
        rd_screen_free (s);
}

void
rd_display_run_idle (RdDisplay *d)
{
    for (unsigned i = d->screens.len; i > 0; i--) {
        if (i > d->screens.len)
            continue;
        RdScreen *s = d->screens.items[i - 1];
        if (s->stopped_waits)
            screen_stopped_idle (s);
    }
}

static void
screen_emit_stopped (RdScreen *s)
{
    if (s->stopped)
        return;
    s->stopped = true;
    for (unsigned i = 0; i < s->captures.len; i++)
        capture_stop (s->captures.items[i]);
    s->stopped_waits = true;
    if (s->display->idle_func != NULL)
        s->display->idle_func (s->display->idle_data);
}

static void
screen_emit (RdScreen *s)
{
    if (s->frame_func == NULL || s->canvas == NULL || s->damage.len == 0) {
        s->damage.len = 0;
        return;
    }
    s->busy++;
    s->frame_func (s->frame_data, s->canvas, s->width, s->height, s->width * 4, (const int *) s->damage.data,
                   (int) s->damage.len);
    s->busy--;
    s->damage.len = 0;
}

static void
screen_add_damage (RdScreen *s, int x, int y, int w, int h)
{
    int x2 = RD_MIN (x + w, s->width);
    int y2 = RD_MIN (y + h, s->height);
    x = RD_MAX (x, 0);
    y = RD_MAX (y, 0);
    if (x2 <= x || y2 <= y)
        return;
    int rect[4] = { x, y, x2 - x, y2 - y };
    rd_ints_add (&s->damage, rect, 4);
}

static void
blit (RdScreen *s, RdCapture *c, int x, int y, int w, int h)
{
    int x2 = RD_MIN (x + w, c->width);
    int y2 = RD_MIN (y + h, c->height);
    x = RD_MAX (x, 0);
    y = RD_MAX (y, 0);
    x2 = RD_MIN (x2, s->width - c->ox);
    y2 = RD_MIN (y2, s->height - c->oy);
    if (x2 <= x || y2 <= y || c->pixels == NULL)
        return;
    for (int row = y; row < y2; row++)
        memcpy (s->canvas + ((size_t) (c->oy + row) * s->width + c->ox + x) * 4,
                c->pixels + (size_t) row * c->stride + (size_t) x * 4, (size_t) (x2 - x) * 4);
    screen_add_damage (s, c->ox + x, c->oy + y, x2 - x, y2 - y);
}

static void
screen_layout (RdScreen *s)
{
    int min_x = INT_MAX, min_y = INT_MAX;
    double scale = 1;

    for (unsigned i = 0; i < s->captures.len; i++) {
        RdCapture *c = s->captures.items[i];
        int lx, ly, lw, lh, pw, ph;
        output_logical (c->output, &lx, &ly, &lw, &lh);
        output_pixels (c->output, &pw, &ph);
        if (c->width > 0)
            pw = c->width;
        min_x = RD_MIN (min_x, lx);
        min_y = RD_MIN (min_y, ly);
        if (lw > 0)
            scale = RD_MAX (scale, (double) pw / lw);
    }
    if (s->captures.len == 0)
        return;

    int width = 0, height = 0;
    bool moved = false;
    unsigned n = s->captures.len;
    int *lx = rd_new (int, n), *ly = rd_new (int, n), *lw = rd_new (int, n), *lh = rd_new (int, n);
    int *pw = rd_new (int, n), *ph = rd_new (int, n), *ox = rd_new (int, n), *oy = rd_new (int, n);
    for (unsigned i = 0; i < n; i++) {
        RdCapture *c = s->captures.items[i];
        output_logical (c->output, &lx[i], &ly[i], &lw[i], &lh[i]);
        output_pixels (c->output, &pw[i], &ph[i]);
        if (c->width > 0) {
            pw[i] = c->width;
            ph[i] = c->height;
        }
    }
    for (unsigned pass = 0; pass < n; pass++) {
        for (unsigned i = 0; i < n; i++) {
            for (unsigned j = 0; j < n; j++) {
                if (j == i)
                    continue;
                if (lx[j] + lw[j] <= lx[i])
                    ox[i] = RD_MAX (ox[i], ox[j] + pw[j]);
                if (ly[j] + lh[j] <= ly[i])
                    oy[i] = RD_MAX (oy[i], oy[j] + ph[j]);
            }
        }
    }
    for (unsigned i = 0; i < n; i++) {
        RdCapture *c = s->captures.items[i];
        if (ox[i] != c->ox || oy[i] != c->oy)
            moved = true;
        c->ox = ox[i];
        c->oy = oy[i];
        width = RD_MAX (width, ox[i] + pw[i]);
        height = RD_MAX (height, oy[i] + ph[i]);
    }
    free (lx); free (ly); free (lw); free (lh); free (pw); free (ph); free (ox); free (oy);
    s->scale = scale;
    s->min_x = min_x;
    s->min_y = min_y;
    if (!moved && width == s->width && height == s->height && s->canvas != NULL)
        return;

    free (s->canvas);
    s->width = width;
    s->height = height;
    s->canvas = rd_alloc ((size_t) width * height * 4);
    s->damage.len = 0;
    bool any = false;
    for (unsigned i = 0; i < s->captures.len; i++) {
        RdCapture *c = s->captures.items[i];
        if (c->has_frame) {
            blit (s, c, 0, 0, c->width, c->height);
            any = true;
        }
    }
    s->damage.len = 0;
    if (any) {
        screen_add_damage (s, 0, 0, width, height);
        screen_emit (s);
    }
}

static void capture_next (RdCapture *c);

static void
frame_transform (void *data, struct ext_image_copy_capture_frame_v1 *frame, uint32_t transform)
{
    (void) data;
    (void) frame;
    (void) transform;
}

static void
frame_damage (void *data, struct ext_image_copy_capture_frame_v1 *frame, int32_t x, int32_t y, int32_t w, int32_t h)
{
    (void) frame;
    RdCapture *c = data;
    int rect[4] = { x, y, w, h };
    rd_ints_add (&c->damage, rect, 4);
}

static void
frame_presentation_time (void *data, struct ext_image_copy_capture_frame_v1 *frame, uint32_t hi, uint32_t lo,
                         uint32_t nsec)
{
    (void) data;
    (void) frame;
    (void) hi;
    (void) lo;
    (void) nsec;
}

static void
frame_ready (void *data, struct ext_image_copy_capture_frame_v1 *frame)
{
    RdCapture *c = data;
    RdScreen *s = c->screen;

    ext_image_copy_capture_frame_v1_destroy (frame);
    c->frame = NULL;
    bool full = !c->has_frame || c->need_full_damage;
    c->need_full_damage = false;
    c->has_frame = true;
    if (full) {
        blit (s, c, 0, 0, c->width, c->height);
    } else {
        int *r = (int *) c->damage.data;
        for (unsigned i = 0; i + 3 < c->damage.len; i += 4)
            blit (s, c, r[i], r[i + 1], r[i + 2], r[i + 3]);
    }
    c->damage.len = 0;
    s->busy++;
    screen_emit (s);
    s->busy--;
    if (s->dead) {
        if (s->busy == 0)
            rd_screen_free (s);
        return;
    }
    capture_next (c);
}

static void
frame_failed (void *data, struct ext_image_copy_capture_frame_v1 *frame, uint32_t reason)
{
    RdCapture *c = data;

    ext_image_copy_capture_frame_v1_destroy (frame);
    c->frame = NULL;
    c->damage.len = 0;
    if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_BUFFER_CONSTRAINTS)
        return;
    if (reason == EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_STOPPED) {
        screen_emit_stopped (c->screen);
        return;
    }
    capture_next (c);
}

static const struct ext_image_copy_capture_frame_v1_listener frame_listener = {
    .transform = frame_transform,
    .damage = frame_damage,
    .presentation_time = frame_presentation_time,
    .ready = frame_ready,
    .failed = frame_failed,
};

static void
capture_next (RdCapture *c)
{
    if (c->session == NULL || c->buffer == NULL || c->frame != NULL)
        return;
    c->frame = ext_image_copy_capture_session_v1_create_frame (c->session);
    ext_image_copy_capture_frame_v1_add_listener (c->frame, &frame_listener, c);
    ext_image_copy_capture_frame_v1_attach_buffer (c->frame, c->buffer);
    if (c->need_full_damage)
        ext_image_copy_capture_frame_v1_damage_buffer (c->frame, 0, 0, c->width, c->height);
    ext_image_copy_capture_frame_v1_capture (c->frame);
    flush (c->screen->display);
}

static void
session_buffer_size (void *data, struct ext_image_copy_capture_session_v1 *session, uint32_t width, uint32_t height)
{
    (void) session;
    RdCapture *c = data;
    c->pending_width = (int) width;
    c->pending_height = (int) height;
}

static void
session_shm_format (void *data, struct ext_image_copy_capture_session_v1 *session, uint32_t format)
{
    (void) session;
    RdCapture *c = data;
    if (format == WL_SHM_FORMAT_XRGB8888 || (format == WL_SHM_FORMAT_ARGB8888 && !c->shm_format_ok)) {
        c->shm_format = format;
        c->shm_format_ok = true;
    }
}

static void
session_dmabuf_device (void *data, struct ext_image_copy_capture_session_v1 *session, struct wl_array *device)
{
    (void) data;
    (void) session;
    (void) device;
}

static void
session_dmabuf_format (void *data, struct ext_image_copy_capture_session_v1 *session, uint32_t format,
                       struct wl_array *modifiers)
{
    (void) data;
    (void) session;
    (void) format;
    (void) modifiers;
}

static void
session_done (void *data, struct ext_image_copy_capture_session_v1 *session)
{
    (void) session;
    RdCapture *c = data;

    if (!c->shm_format_ok) {
        rd_log ("rd_wayland: the compositor offers no 32 bit shm format");
        return;
    }
    if (c->buffer == NULL || c->pending_width != c->width || c->pending_height != c->height) {
        if (c->frame != NULL) {
            ext_image_copy_capture_frame_v1_destroy (c->frame);
            c->frame = NULL;
        }
        if (!create_buffer (c)) {
            rd_log ("rd_wayland: cannot allocate the capture buffer");
            return;
        }
        screen_layout (c->screen);
        if (c->screen->dead)
            return;
    }
    capture_next (c);
}

static void
session_stopped (void *data, struct ext_image_copy_capture_session_v1 *session)
{
    (void) session;
    RdCapture *c = data;
    RdScreen *s = c->screen;
    if (s->output_name == NULL && s->captures.len > 1) {
        rd_list_remove (&s->captures, c);
        capture_free (c);
        screen_layout (s);
        return;
    }
    screen_emit_stopped (s);
}

static const struct ext_image_copy_capture_session_v1_listener session_listener = {
    .buffer_size = session_buffer_size,
    .shm_format = session_shm_format,
    .dmabuf_device = session_dmabuf_device,
    .dmabuf_format = session_dmabuf_format,
    .done = session_done,
    .stopped = session_stopped,
};

static void
screen_add_capture (RdScreen *s, RdOutput *o)
{
    RdDisplay *d = s->display;
    RdCapture *c = rd_new (RdCapture, 1);
    c->screen = s;
    c->output = o;
    c->source = ext_output_image_capture_source_manager_v1_create_source (d->source_manager, o->output);
    c->session = ext_image_copy_capture_manager_v1_create_session (
        d->copy_manager, c->source, s->paint_cursor ? EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS : 0);
    ext_image_copy_capture_session_v1_add_listener (c->session, &session_listener, c);
    rd_list_add (&s->captures, c);
}

static RdCapture *
screen_capture_for (RdScreen *s, RdOutput *o)
{
    for (unsigned i = 0; i < s->captures.len; i++) {
        RdCapture *c = s->captures.items[i];
        if (c->output == o)
            return c;
    }
    return NULL;
}

static void
screen_output_changed (RdScreen *s, RdOutput *o)
{
    if (s->stopped || s->dead)
        return;
    if (screen_capture_for (s, o) != NULL) {
        screen_layout (s);
        return;
    }
    if (s->output_name == NULL && o->name != NULL) {
        screen_add_capture (s, o);
        screen_layout (s);
        flush (s->display);
    }
}

static void
screen_output_removed (RdScreen *s, RdOutput *o)
{
    RdCapture *c = screen_capture_for (s, o);
    if (c == NULL)
        return;
    rd_list_remove (&s->captures, c);
    capture_free (c);
    if (s->captures.len == 0 || s->output_name != NULL) {
        screen_emit_stopped (s);
        return;
    }
    screen_layout (s);
}

RdScreen *
rd_screen_new (RdDisplay *d, const char *output, bool paint_cursor, RdFrameFunc frame_func, void *frame_data,
               RdStoppedFunc stopped_func, void *stopped_data)
{
    if (!rd_display_can_capture (d))
        return NULL;
    bool all = output == NULL || output[0] == '\0' || rd_same (output, "all");
    if (!all && find_output (d, output) == NULL)
        return NULL;

    RdScreen *s = rd_new (RdScreen, 1);
    s->display = d;
    s->output_name = all ? NULL : rd_strdup (output);
    s->paint_cursor = paint_cursor;
    s->scale = 1;
    s->frame_func = frame_func;
    s->frame_data = frame_data;
    s->stopped_func = stopped_func;
    s->stopped_data = stopped_data;
    for (unsigned i = 0; i < d->outputs.len; i++) {
        RdOutput *o = d->outputs.items[i];
        if (!o->ready || o->name == NULL)
            continue;
        if (all || rd_same (o->name, output))
            screen_add_capture (s, o);
    }
    if (s->captures.len == 0) {
        rd_list_clear (&s->captures);
        rd_ints_clear (&s->damage);
        free (s->output_name);
        free (s);
        return NULL;
    }
    rd_list_add (&d->screens, s);
    screen_layout (s);
    flush (d);
    return s;
}

void
rd_screen_free (RdScreen *s)
{
    if (s == NULL)
        return;
    if (s->busy > 0) {
        s->dead = true;
        s->frame_func = NULL;
        s->stopped_func = NULL;
        return;
    }
    if (s->display != NULL)
        rd_list_remove (&s->display->screens, s);
    for (unsigned i = 0; i < s->captures.len; i++)
        capture_free (s->captures.items[i]);
    rd_list_clear (&s->captures);
    rd_ints_clear (&s->damage);
    if (s->display != NULL)
        flush (s->display);
    free (s->canvas);
    free (s->output_name);
    free (s);
}

int
rd_screen_get_width (RdScreen *s)
{
    return s->width;
}

int
rd_screen_get_height (RdScreen *s)
{
    return s->height;
}

static void
pointer_layout (RdDisplay *d, double lx, double ly)
{
    if (d->pointer == NULL)
        return;
    int bx = INT_MAX, by = INT_MAX, bx2 = INT_MIN, by2 = INT_MIN;
    for (unsigned i = 0; i < d->outputs.len; i++) {
        RdOutput *o = d->outputs.items[i];
        if (!o->ready)
            continue;
        int x, y, w, h;
        output_logical (o, &x, &y, &w, &h);
        bx = RD_MIN (bx, x);
        by = RD_MIN (by, y);
        bx2 = RD_MAX (bx2, x + w);
        by2 = RD_MAX (by2, y + h);
    }
    if (bx2 <= bx || by2 <= by)
        return;
    uint32_t ext_x = (uint32_t) (bx2 - bx) * RD_POINTER_RESOLUTION;
    uint32_t ext_y = (uint32_t) (by2 - by) * RD_POINTER_RESOLUTION;
    double px = RD_CLAMP ((lx - bx) * RD_POINTER_RESOLUTION, 0, ext_x - 1);
    double py = RD_CLAMP ((ly - by) * RD_POINTER_RESOLUTION, 0, ext_y - 1);
    zwlr_virtual_pointer_v1_motion_absolute (d->pointer, now_ms (), (uint32_t) px, (uint32_t) py, ext_x, ext_y);
    zwlr_virtual_pointer_v1_frame (d->pointer);
    flush (d);
}

void
rd_screen_pointer_motion (RdScreen *s, double x, double y)
{
    if (s->display == NULL || s->stopped)
        return;
    for (unsigned i = 0; i < s->captures.len; i++) {
        RdCapture *c = s->captures.items[i];
        int w = c->width > 0 ? c->width : 0;
        int h = c->height > 0 ? c->height : 0;
        if (x < c->ox || y < c->oy || x >= c->ox + w || y >= c->oy + h)
            continue;
        int lx, ly, lw, lh;
        output_logical (c->output, &lx, &ly, &lw, &lh);
        pointer_layout (s->display, lx + (x - c->ox) * lw / w, ly + (y - c->oy) * lh / h);
        return;
    }
    pointer_layout (s->display, s->min_x + x / s->scale, s->min_y + y / s->scale);
}

void
rd_display_pointer_motion_output (RdDisplay *d, const char *name, double x, double y)
{
    RdOutput *o = name != NULL && name[0] != '\0' ? find_output (d, name) : NULL;
    if (o == NULL && d->outputs.len > 0)
        o = d->outputs.items[0];
    if (o == NULL)
        return;
    int lx, ly, lw, lh;
    output_logical (o, &lx, &ly, &lw, &lh);
    pointer_layout (d, lx + RD_CLAMP (x, 0, lw), ly + RD_CLAMP (y, 0, lh));
}

static bool
send_keymap_text (RdDisplay *d, const char *text)
{
    size_t size = strlen (text) + 1;
    int fd = memfd_create ("singularity-remote-keymap", MFD_CLOEXEC);
    bool ok = fd >= 0 && write (fd, text, size) == (ssize_t) size;
    if (ok)
        zwp_virtual_keyboard_v1_keymap (d->keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t) size);
    if (fd >= 0)
        close (fd);
    return ok;
}

static bool
install_keymap (RdDisplay *d, const char *text)
{
    struct xkb_keymap *keymap = xkb_keymap_new_from_string (d->xkb, text, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                            XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (keymap == NULL)
        return false;
    char *raw = xkb_keymap_get_as_string (keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    if (d->keyboard != NULL && !send_keymap_text (d, raw)) {
        free (raw);
        xkb_keymap_unref (keymap);
        return false;
    }
    free (d->sent_text);
    d->sent_text = rd_strdup (raw);
    free (raw);
    if (d->state != NULL)
        xkb_state_unref (d->state);
    if (d->keymap != NULL)
        xkb_keymap_unref (d->keymap);
    d->keymap = keymap;
    d->state = xkb_state_new (keymap);
    flush (d);
    return true;
}

static void
forget_pressed (RdDisplay *d)
{
    for (unsigned i = 0; i < d->pressed_syms.len; i++)
        free (d->pressed_syms.values[i]);
    rd_map_clear (&d->pressed_syms);
}

static void
adopt_keymap (RdDisplay *d, char *text)
{
    if (text == NULL)
        return;
    if (rd_same (text, d->sent_text) || rd_same (text, d->base_text)) {
        free (text);
        return;
    }
    struct xkb_keymap *base = xkb_keymap_new_from_string (d->xkb, text, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                          XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (base == NULL) {
        free (text);
        return;
    }
    if (d->base_keymap != NULL)
        xkb_keymap_unref (d->base_keymap);
    d->base_keymap = base;
    free (d->base_text);
    d->base_text = text;
    d->n_extra = 0;
    forget_pressed (d);
    if (!install_keymap (d, text)) {
        rd_log ("rd_wayland: cannot use the keymap of the session");
        return;
    }
    char *layouts = rd_display_get_keymap_layouts (d);
    rd_log ("rd_wayland: typing with the %s keyboard layout", layouts);
    free (layouts);
}

static void
keyboard_keymap (void *data, struct wl_keyboard *keyboard, uint32_t format, int32_t fd, uint32_t size)
{
    (void) keyboard;
    RdDisplay *d = data;
    char *text = NULL;

    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && size > 0) {
        char *map = mmap (NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            text = rd_keymap_normalize (d->xkb, map);
            munmap (map, size);
        }
    }
    close (fd);
    adopt_keymap (d, text);
}

static void
setup_input (RdDisplay *d)
{
    if (d->seat == NULL)
        return;
    if (d->pointer_manager != NULL)
        d->pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer (d->pointer_manager, d->seat);
    if (d->keyboard_manager != NULL)
        d->keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard (d->keyboard_manager, d->seat);
}

char *
rd_display_get_keymap_layouts (RdDisplay *d)
{
    if (d->keymap == NULL)
        return rd_strdup ("");
    RdBytes s = { 0 };
    for (xkb_layout_index_t i = 0; i < xkb_keymap_num_layouts (d->keymap); i++) {
        const char *name = xkb_keymap_layout_get_name (d->keymap, i);
        if (s.len > 0)
            rd_bytes_text (&s, ", ");
        rd_bytes_text (&s, name != NULL ? name : "?");
    }
    return rd_bytes_take_text (&s);
}

void
rd_display_pointer_motion (RdDisplay *d, double dx, double dy)
{
    if (d->pointer == NULL)
        return;
    zwlr_virtual_pointer_v1_motion (d->pointer, now_ms (), wl_fixed_from_double (dx), wl_fixed_from_double (dy));
    zwlr_virtual_pointer_v1_frame (d->pointer);
    flush (d);
}

void
rd_display_pointer_button (RdDisplay *d, uint32_t button, bool pressed)
{
    if (d->pointer == NULL)
        return;
    if (pressed == rd_map_has (&d->pressed_buttons, button))
        return;
    if (pressed)
        rd_map_set (&d->pressed_buttons, button, NULL);
    else
        rd_map_take (&d->pressed_buttons, button);
    zwlr_virtual_pointer_v1_button (d->pointer, now_ms (), button,
                                    pressed ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
    zwlr_virtual_pointer_v1_frame (d->pointer);
    flush (d);
}

void
rd_display_pointer_axis (RdDisplay *d, uint32_t axis, double value)
{
    if (d->pointer == NULL || axis > 1)
        return;
    zwlr_virtual_pointer_v1_axis_source (d->pointer, WL_POINTER_AXIS_SOURCE_FINGER);
    zwlr_virtual_pointer_v1_axis (d->pointer, now_ms (), axis, wl_fixed_from_double (value));
    zwlr_virtual_pointer_v1_frame (d->pointer);
    flush (d);
}

void
rd_display_pointer_axis_discrete (RdDisplay *d, uint32_t axis, int steps)
{
    if (d->pointer == NULL || axis > 1 || steps == 0)
        return;
    zwlr_virtual_pointer_v1_axis_source (d->pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
    zwlr_virtual_pointer_v1_axis_discrete (d->pointer, now_ms (), axis, wl_fixed_from_double (steps * 15.0), steps);
    zwlr_virtual_pointer_v1_frame (d->pointer);
    flush (d);
}

static void
send_modifiers (RdDisplay *d)
{
    zwp_virtual_keyboard_v1_modifiers (d->keyboard, xkb_state_serialize_mods (d->state, XKB_STATE_MODS_DEPRESSED),
                                       xkb_state_serialize_mods (d->state, XKB_STATE_MODS_LATCHED),
                                       xkb_state_serialize_mods (d->state, XKB_STATE_MODS_LOCKED),
                                       xkb_state_serialize_layout (d->state, XKB_STATE_LAYOUT_EFFECTIVE));
}

static void
send_key (RdDisplay *d, xkb_keycode_t keycode, bool pressed)
{
    zwp_virtual_keyboard_v1_key (d->keyboard, now_ms (), keycode - 8,
                                 pressed ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
    xkb_state_update_key (d->state, keycode, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
    send_modifiers (d);
}

static bool
extend_keymap (RdDisplay *d, xkb_keysym_t keysym)
{
    if (d->base_text == NULL || d->base_keymap == NULL)
        return false;
    if (d->n_extra >= RD_MAX_EXTRA_KEYSYMS)
        d->n_extra = 0;
    d->extra[d->n_extra++] = keysym;
    char *text = rd_keymap_add_keysyms (d->base_text, d->base_keymap, d->extra, d->n_extra);
    if (text == NULL) {
        d->n_extra--;
        return false;
    }
    bool busy = d->pressed_syms.len > 0 || d->pressed_codes.len > 0;
    if (busy) {
        d->n_extra--;
        free (text);
        return false;
    }
    bool ok = install_keymap (d, text);
    free (text);
    if (!ok)
        d->n_extra--;
    return ok;
}

bool
rd_display_keysym (RdDisplay *d, uint32_t keysym, bool pressed)
{
    if (d->keyboard == NULL || d->keymap == NULL)
        return false;

    uint32_t key = keysym;
    if (!pressed) {
        RdPressed *p = rd_map_get (&d->pressed_syms, key);
        if (p == NULL)
            return true;
        xkb_keycode_t code = p->keycode;
        bool was_override = p->override;
        free (rd_map_take (&d->pressed_syms, key));
        if (was_override) {
            zwp_virtual_keyboard_v1_key (d->keyboard, now_ms (), code - 8, WL_KEYBOARD_KEY_STATE_RELEASED);
        } else {
            send_key (d, code, false);
        }
        flush (d);
        return true;
    }

    if (rd_map_has (&d->pressed_syms, key))
        rd_display_keysym (d, keysym, false);

    xkb_layout_index_t layout = xkb_state_serialize_layout (d->state, XKB_STATE_LAYOUT_EFFECTIVE);
    RdKeyTarget target;
    if (!rd_keymap_find (d->keymap, keysym, layout, &target)) {
        if (!rd_keysym_is_text (keysym) || !extend_keymap (d, keysym) ||
            !rd_keymap_find (d->keymap, keysym, layout, &target))
            return false;
    }

    bool override = false;
    if (rd_keysym_is_text (keysym)) {
        override = xkb_state_key_get_one_sym (d->state, target.keycode) != keysym ||
                   xkb_state_key_get_layout (d->state, target.keycode) != target.layout;
    }

    RdPressed *p = rd_new (RdPressed, 1);
    p->keycode = target.keycode;
    p->override = override;
    rd_map_set (&d->pressed_syms, key, p);

    if (override) {
        xkb_mod_mask_t depressed = xkb_state_serialize_mods (d->state, XKB_STATE_MODS_DEPRESSED);
        xkb_mod_mask_t latched = xkb_state_serialize_mods (d->state, XKB_STATE_MODS_LATCHED);
        xkb_mod_mask_t locked = xkb_state_serialize_mods (d->state, XKB_STATE_MODS_LOCKED);
        zwp_virtual_keyboard_v1_modifiers (d->keyboard, (depressed & ~target.level_mods) | target.mods,
                                           latched & ~target.level_mods, locked & ~target.level_mods,
                                           target.layout);
        zwp_virtual_keyboard_v1_key (d->keyboard, now_ms (), target.keycode - 8, WL_KEYBOARD_KEY_STATE_PRESSED);
        send_modifiers (d);
    } else {
        send_key (d, target.keycode, true);
    }
    flush (d);
    return true;
}

void
rd_display_keycode (RdDisplay *d, uint32_t keycode, bool pressed)
{
    if (d->keyboard == NULL || d->keymap == NULL)
        return;
    xkb_keycode_t code = keycode + 8;
    uint32_t key = code;
    if (pressed == rd_map_has (&d->pressed_codes, key))
        return;
    if (pressed)
        rd_map_set (&d->pressed_codes, key, NULL);
    else
        rd_map_take (&d->pressed_codes, key);
    send_key (d, code, pressed);
    flush (d);
}

void
rd_display_release_all (RdDisplay *d)
{
    if (d->keyboard != NULL && d->keymap != NULL) {
        for (unsigned i = 0; i < d->pressed_syms.len; i++) {
            RdPressed *p = d->pressed_syms.values[i];
            zwp_virtual_keyboard_v1_key (d->keyboard, now_ms (), p->keycode - 8, WL_KEYBOARD_KEY_STATE_RELEASED);
            xkb_state_update_key (d->state, p->keycode, XKB_KEY_UP);
        }
        forget_pressed (d);
        for (unsigned i = 0; i < d->pressed_codes.len; i++) {
            uint32_t code = d->pressed_codes.keys[i];
            zwp_virtual_keyboard_v1_key (d->keyboard, now_ms (), code - 8,
                                         WL_KEYBOARD_KEY_STATE_RELEASED);
            xkb_state_update_key (d->state, code, XKB_KEY_UP);
        }
        rd_map_clear (&d->pressed_codes);
        send_modifiers (d);
    }
    if (d->pointer != NULL) {
        for (unsigned i = 0; i < d->pressed_buttons.len; i++)
            zwlr_virtual_pointer_v1_button (d->pointer, now_ms (), d->pressed_buttons.keys[i],
                                            WL_POINTER_BUTTON_STATE_RELEASED);
        if (d->pressed_buttons.len > 0)
            zwlr_virtual_pointer_v1_frame (d->pointer);
        rd_map_clear (&d->pressed_buttons);
    }
    flush (d);
}

static void
offer_free (RdOffer *offer)
{
    for (unsigned i = 0; i < offer->mime_types.len; i++)
        free (offer->mime_types.items[i]);
    rd_list_clear (&offer->mime_types);
    free (offer);
}

static void
offer_offer (void *data, struct ext_data_control_offer_v1 *offer, const char *mime_type)
{
    (void) offer;
    RdOffer *o = data;
    rd_list_add (&o->mime_types, rd_strdup (mime_type));
}

static const struct ext_data_control_offer_v1_listener offer_listener = {
    .offer = offer_offer,
};

static void
destroy_offer (struct ext_data_control_offer_v1 *offer)
{
    if (offer == NULL)
        return;
    RdOffer *o = ext_data_control_offer_v1_get_user_data (offer);
    if (o != NULL)
        offer_free (o);
    ext_data_control_offer_v1_destroy (offer);
}

static void
device_data_offer (void *data, struct ext_data_control_device_v1 *device, struct ext_data_control_offer_v1 *offer)
{
    (void) device;
    RdOffer *o = rd_new (RdOffer, 1);
    o->display = data;
    ext_data_control_offer_v1_add_listener (offer, &offer_listener, o);
}

static char **
offer_mime_types (struct ext_data_control_offer_v1 *offer)
{
    RdList list = { 0 };
    if (offer != NULL) {
        RdOffer *o = ext_data_control_offer_v1_get_user_data (offer);
        for (unsigned i = 0; o != NULL && i < o->mime_types.len; i++)
            rd_list_add (&list, rd_strdup (o->mime_types.items[i]));
    }
    rd_list_add (&list, NULL);
    return (char **) list.items;
}

void
rd_free_texts (char **texts)
{
    for (unsigned i = 0; texts != NULL && texts[i] != NULL; i++)
        free (texts[i]);
    free (texts);
}

static void
device_selection (void *data, struct ext_data_control_device_v1 *device, struct ext_data_control_offer_v1 *offer)
{
    (void) device;
    RdDisplay *d = data;

    destroy_offer (d->selection);
    d->selection = offer;
    if (d->clipboard_func != NULL) {
        char **types = offer_mime_types (offer);
        d->clipboard_func (d->clipboard_data, types, d->own_source != NULL);
        rd_free_texts (types);
    }
}

static void
device_finished (void *data, struct ext_data_control_device_v1 *device)
{
    RdDisplay *d = data;
    ext_data_control_device_v1_destroy (device);
    if (d->data_device == device)
        d->data_device = NULL;
}

static void
device_primary_selection (void *data, struct ext_data_control_device_v1 *device,
                          struct ext_data_control_offer_v1 *offer)
{
    (void) data;
    (void) device;
    destroy_offer (offer);
}

static const struct ext_data_control_device_v1_listener device_listener = {
    .data_offer = device_data_offer,
    .selection = device_selection,
    .finished = device_finished,
    .primary_selection = device_primary_selection,
};

static void
setup_clipboard (RdDisplay *d)
{
    if (d->data_manager == NULL || d->seat == NULL)
        return;
    d->data_device = ext_data_control_manager_v1_get_data_device (d->data_manager, d->seat);
    ext_data_control_device_v1_add_listener (d->data_device, &device_listener, d);
}

void
rd_display_watch_clipboard (RdDisplay *d, RdClipboardFunc func, void *user_data)
{
    d->clipboard_func = func;
    d->clipboard_data = user_data;
}

char *
rd_display_text_mime_type (RdDisplay *d)
{
    static const char *preferred[] = { "text/plain;charset=utf-8", "UTF8_STRING", "text/plain", "STRING", "TEXT" };
    if (d->selection == NULL)
        return NULL;
    RdOffer *o = ext_data_control_offer_v1_get_user_data (d->selection);
    for (unsigned p = 0; o != NULL && p < RD_COUNT (preferred); p++) {
        for (unsigned i = 0; i < o->mime_types.len; i++) {
            if (rd_same (o->mime_types.items[i], preferred[p]))
                return rd_strdup (preferred[p]);
        }
    }
    return NULL;
}

bool
rd_display_receive_clipboard (RdDisplay *d, const char *mime_type, int fd)
{
    if (d->selection == NULL) {
        close (fd);
        return false;
    }
    ext_data_control_offer_v1_receive (d->selection, mime_type, fd);
    flush (d);
    close (fd);
    return true;
}

static void
source_send (void *data, struct ext_data_control_source_v1 *source, const char *mime_type, int32_t fd)
{
    RdDisplay *d = data;

    if (source != d->own_source) {
        close (fd);
        return;
    }
    if (d->own_text != NULL) {
        size_t len = strlen (d->own_text);
        size_t done = 0;
        int flags = fcntl (fd, F_GETFL);
        if (flags >= 0)
            fcntl (fd, F_SETFL, flags & ~O_NONBLOCK);
        while (done < len) {
            ssize_t n = write (fd, d->own_text + done, len - done);
            if (n < 0 && errno == EINTR)
                continue;
            if (n <= 0)
                break;
            done += (size_t) n;
        }
        close (fd);
        return;
    }
    if (d->send_func != NULL)
        d->send_func (d->send_data, mime_type, fd);
    else
        close (fd);
}

static void
source_cancelled (void *data, struct ext_data_control_source_v1 *source)
{
    RdDisplay *d = data;
    if (d->own_source == source) {
        d->own_source = NULL;
        free (d->own_text);
    d->own_text = NULL;
        d->send_func = NULL;
        d->send_data = NULL;
    }
    ext_data_control_source_v1_destroy (source);
}

static const struct ext_data_control_source_v1_listener source_listener = {
    .send = source_send,
    .cancelled = source_cancelled,
};

static void
set_source (RdDisplay *d, const char *const *mime_types)
{
    if (d->data_device == NULL || d->data_manager == NULL)
        return;
    struct ext_data_control_source_v1 *old = d->own_source;
    d->own_source = ext_data_control_manager_v1_create_data_source (d->data_manager);
    ext_data_control_source_v1_add_listener (d->own_source, &source_listener, d);
    for (unsigned i = 0; mime_types[i] != NULL; i++)
        ext_data_control_source_v1_offer (d->own_source, mime_types[i]);
    ext_data_control_device_v1_set_selection (d->data_device, d->own_source);
    if (old != NULL)
        ext_data_control_source_v1_destroy (old);
    flush (d);
}

void
rd_display_offer_clipboard (RdDisplay *d, char **mime_types, RdSendFunc func, void *user_data)
{
    free (d->own_text);
    d->own_text = NULL;
    d->send_func = func;
    d->send_data = user_data;
    if (mime_types == NULL || mime_types[0] == NULL) {
        if (d->data_device != NULL)
            ext_data_control_device_v1_set_selection (d->data_device, NULL);
        flush (d);
        return;
    }
    set_source (d, (const char *const *) mime_types);
}

void
rd_display_set_clipboard_text (RdDisplay *d, const char *text)
{
    static const char *types[] = { "text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT", NULL };
    d->send_func = NULL;
    d->send_data = NULL;
    set_source (d, types);
    free (d->own_text);
    d->own_text = rd_strdup (text);
}

void
rd_display_free (RdDisplay *d)
{
    if (d == NULL)
        return;
    for (unsigned j = 0; j < d->screens.len; j++) {
        RdScreen *s = d->screens.items[j];
        for (unsigned i = 0; i < s->captures.len; i++)
            capture_free (s->captures.items[i]);
        s->captures.len = 0;
        s->display = NULL;
        s->stopped = true;
    }
    rd_list_clear (&d->screens);
    if (!d->broken) {
        rd_display_release_all (d);
        destroy_offer (d->selection);
        if (d->own_source != NULL)
            ext_data_control_source_v1_destroy (d->own_source);
        if (d->data_device != NULL)
            ext_data_control_device_v1_destroy (d->data_device);
        if (d->pointer != NULL)
            zwlr_virtual_pointer_v1_destroy (d->pointer);
        if (d->keyboard != NULL)
            zwp_virtual_keyboard_v1_destroy (d->keyboard);
        if (d->wl_keyboard != NULL)
            wl_keyboard_release (d->wl_keyboard);
        wl_display_roundtrip (d->wl);
    }
    for (unsigned i = 0; i < d->outputs.len; i++)
        output_free (d->outputs.items[i]);
    rd_list_clear (&d->outputs);
    if (d->state != NULL)
        xkb_state_unref (d->state);
    if (d->keymap != NULL)
        xkb_keymap_unref (d->keymap);
    if (d->base_keymap != NULL)
        xkb_keymap_unref (d->base_keymap);
    if (d->xkb != NULL)
        xkb_context_unref (d->xkb);
    free (d->base_text);
    free (d->sent_text);
    free (d->own_text);
    forget_pressed (d);
    rd_map_clear (&d->pressed_codes);
    rd_map_clear (&d->pressed_buttons);
    wl_display_disconnect (d->wl);
    free (d);
}

/// Offers the types of a text that holds one of them on each line.
void
rd_display_offer_clipboard_lines (RdDisplay *d, const char *lines, RdSendFunc func, void *user_data)
{
    RdList types = { 0 };
    char *copy = rd_strdup (lines);
    char *rest = NULL;
    for (char *type = strtok_r (copy, "\n", &rest); type != NULL; type = strtok_r (NULL, "\n", &rest))
        rd_list_add (&types, type);
    rd_list_add (&types, NULL);
    rd_display_offer_clipboard (d, (char **) types.items, func, user_data);
    rd_list_clear (&types);
    free (copy);
}
