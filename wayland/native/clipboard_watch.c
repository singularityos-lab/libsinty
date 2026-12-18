#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <linux/input-event-codes.h>

#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#include "connection.h"
#include "ptrmap.h"

#include "ext-data-control-v1-client-protocol.h"
#include "virtual-keyboard-unstable-v1-client-protocol.h"
#include "clipboard_watch.h"

static struct wl_display *display = NULL;
static struct ext_data_control_manager_v1 *manager = NULL;
static struct ext_data_control_device_v1 *device = NULL;
static struct zwp_virtual_keyboard_manager_v1 *vk_manager = NULL;
static struct zwp_virtual_keyboard_v1 *vkbd = NULL;
static SingularityClipboardFunc callback = NULL;
static void *callback_data = NULL;
static struct ext_data_control_source_v1 *own_source = NULL;
static SingularityOfferFunc inspect_offer = NULL;
static void *observer = NULL;
static uint64_t generation = 0;
static uint32_t vk_time = 0;

typedef struct {
    size_t refs;
    size_t len;
    uint8_t data[];
} Payload;

static Payload *own_data = NULL;

typedef struct {
    SintyPtrList mimes;
} OfferInfo;

enum { JOB_READ, JOB_WRITE };

typedef struct {
    int fd;
    int kind;
    char *mime;
    uint8_t *buf;
    size_t len;
    size_t capacity;
    size_t limit;
    uint64_t generation;
    Payload *payload;
    size_t offset;
} IoJob;

static SintyPtrList jobs;

static Payload *payload_new(const uint8_t *data, size_t len) {
    Payload *payload = malloc(sizeof *payload + len);
    if (payload == NULL) return NULL;
    payload->refs = 1;
    payload->len = len;
    if (len > 0) memcpy(payload->data, data, len);
    return payload;
}

static Payload *payload_ref(Payload *payload) {
    payload->refs++;
    return payload;
}

static void payload_unref(Payload *payload) {
    if (payload != NULL && --payload->refs == 0) free(payload);
}

static void offer_mime(void *data, struct ext_data_control_offer_v1 *offer, const char *mime) {
    (void) offer;
    OfferInfo *info = data;
    char *copy = sinty_wayland_strdup(mime);
    if (copy != NULL && !sinty_ptrlist_add(&info->mimes, copy)) free(copy);
}

static const struct ext_data_control_offer_v1_listener offer_listener = { offer_mime };

static void free_offer(struct ext_data_control_offer_v1 *offer) {
    OfferInfo *info = ext_data_control_offer_v1_get_user_data(offer);
    if (info != NULL) {
        for (size_t i = 0; i < info->mimes.len; i++) free(info->mimes.items[i]);
        free(info->mimes.items);
        free(info);
    }
    ext_data_control_offer_v1_destroy(offer);
}

static void device_data_offer(void *data, struct ext_data_control_device_v1 *dev,
                              struct ext_data_control_offer_v1 *offer) {
    (void) data; (void) dev;
    OfferInfo *info = calloc(1, sizeof *info);
    ext_data_control_offer_v1_add_listener(offer, &offer_listener, info);
}

int singularity_clipboard_has_mime(void *handle, const char *mime) {
    OfferInfo *info = ext_data_control_offer_v1_get_user_data(handle);
    if (!info || !mime) return 0;
    for (size_t i = 0; i < info->mimes.len; i++) {
        if (strcmp(info->mimes.items[i], mime) == 0) return 1;
    }
    return 0;
}

static void job_free(IoJob *job) {
    sinty_ptrlist_remove(&jobs, job);
    close(job->fd);
    free(job->mime);
    free(job->buf);
    payload_unref(job->payload);
    free(job);
}

static IoJob *job_for(int fd) {
    for (size_t i = 0; i < jobs.len; i++) {
        IoJob *job = jobs.items[i];
        if (job->fd == fd) return job;
    }
    return NULL;
}

static int job_start(IoJob *job, uint32_t events) {
    if (!sinty_ptrlist_add(&jobs, job)) {
        close(job->fd);
        free(job->mime);
        free(job->buf);
        payload_unref(job->payload);
        free(job);
        return 0;
    }
    sinty_wayland_watch_fd(job->fd, events);
    return 1;
}

static int read_ready(IoJob *job, uint32_t condition) {
    if (job->generation != generation) {
        job_free(job);
        return 0;
    }
    uint8_t chunk[65536];
    ssize_t size = read(job->fd, chunk, sizeof chunk);
    if (size < 0 && (errno == EAGAIN || errno == EINTR)) {
        if (condition & (SINGULARITY_CLIPBOARD_HUP | SINGULARITY_CLIPBOARD_ERR)) {
            job_free(job);
            return 0;
        }
        return 1;
    }
    if (size < 0) {
        job_free(job);
        return 0;
    }
    if (size > 0) {
        size_t count = (size_t) size;
        if (job->len + count > job->limit) {
            job_free(job);
            return 0;
        }
        if (job->len + count > job->capacity) {
            size_t capacity = job->capacity == 0 ? 65536 : job->capacity;
            while (job->len + count > capacity) capacity *= 2;
            uint8_t *grown = realloc(job->buf, capacity);
            if (grown == NULL) {
                job_free(job);
                return 0;
            }
            job->buf = grown;
            job->capacity = capacity;
        }
        memcpy(job->buf + job->len, chunk, count);
        job->len += count;
        return 1;
    }
    if (job->len > 0 && callback != NULL)
        callback(job->mime, job->buf, job->len, callback_data);
    job_free(job);
    return 0;
}

static int write_ready(IoJob *job, uint32_t condition) {
    if (condition & (SINGULARITY_CLIPBOARD_HUP | SINGULARITY_CLIPBOARD_ERR)) {
        job_free(job);
        return 0;
    }
    while (job->offset < job->payload->len) {
        ssize_t written = write(job->fd, job->payload->data + job->offset, job->payload->len - job->offset);
        if (written < 0 && errno == EINTR) continue;
        if (written < 0 && errno == EAGAIN) return 1;
        if (written <= 0) {
            job_free(job);
            return 0;
        }
        job->offset += (size_t) written;
    }
    job_free(job);
    return 0;
}

int singularity_clipboard_fd_ready(int fd, uint32_t condition) {
    IoJob *job = job_for(fd);
    if (job == NULL) return 0;
    return job->kind == JOB_READ ? read_ready(job, condition) : write_ready(job, condition);
}

static void device_selection(void *data, struct ext_data_control_device_v1 *dev,
                             struct ext_data_control_offer_v1 *offer) {
    (void) data; (void) dev;
    if (offer == NULL) return;
    OfferInfo *info = ext_data_control_offer_v1_get_user_data(offer);
    if (info == NULL) {
        ext_data_control_offer_v1_destroy(offer);
        return;
    }
    if (inspect_offer != NULL) inspect_offer(offer);
    free_offer(offer);
}

void singularity_clipboard_receive(void *handle, const char *mime, unsigned int limit) {
    struct ext_data_control_offer_v1 *offer = handle;
    int fds[2];
    if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) return;
    IoJob *job = calloc(1, sizeof *job);
    if (job == NULL) {
        close(fds[0]);
        close(fds[1]);
        return;
    }
    job->fd = fds[0];
    job->kind = JOB_READ;
    job->mime = sinty_wayland_strdup(mime);
    job->limit = limit;
    job->generation = generation;
    ext_data_control_offer_v1_receive(offer, mime, fds[1]);
    close(fds[1]);
    wl_display_flush(display);
    job_start(job, SINGULARITY_CLIPBOARD_IN);
}

static void device_finished(void *data, struct ext_data_control_device_v1 *dev) {
    (void) data;
    ext_data_control_device_v1_destroy(dev);
    if (dev == device) device = NULL;
}

static void device_primary(void *data, struct ext_data_control_device_v1 *dev,
                           struct ext_data_control_offer_v1 *offer) {
    (void) data; (void) dev;
    if (offer != NULL) free_offer(offer);
}

static const struct ext_data_control_device_v1_listener device_listener = {
    device_data_offer, device_selection, device_finished, device_primary,
};

static void reg_global(void *data, struct wl_registry *r, uint32_t name, const char *iface, uint32_t ver) {
    (void) data; (void) ver;
    if (strcmp(iface, ext_data_control_manager_v1_interface.name) == 0) {
        manager = wl_registry_bind(r, name, &ext_data_control_manager_v1_interface, 1);
    } else if (strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name) == 0) {
        vk_manager = wl_registry_bind(r, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
    }
}

static void reg_remove(void *data, struct wl_registry *r, uint32_t name) {
    (void) data; (void) r; (void) name;
}

static const struct wl_registry_listener reg_listener = { reg_global, reg_remove };

static int ensure_globals(void) {
    if (display != NULL) return manager != NULL;
    display = sinty_wayland_display();
    if (display == NULL) return 0;
    struct wl_registry *reg = wl_display_get_registry(display);
    wl_registry_add_listener(reg, &reg_listener, NULL);
    wl_display_roundtrip(display);
    return manager != NULL;
}

int singularity_clipboard_watch_available(void) {
    return ensure_globals();
}

void singularity_clipboard_watch_stop(void *session) {
    if (session != observer) return;
    generation++;
    inspect_offer = NULL;
    callback = NULL;
    callback_data = NULL;
    observer = NULL;
}

int singularity_clipboard_watch_start(void *session, SingularityOfferFunc inspect,
                                            SingularityClipboardFunc func, void *user_data) {
    if (!ensure_globals()) {
        fprintf(stderr, "clipboard: the compositor has no ext-data-control-v1, clipboard history is limited\n");
        return 0;
    }
    if (device == NULL) {
        struct wl_seat *seat = sinty_wayland_seat();
        if (seat == NULL) return 0;
        device = ext_data_control_manager_v1_get_data_device(manager, seat);
        if (device == NULL) return 0;
        ext_data_control_device_v1_add_listener(device, &device_listener, NULL);
        wl_display_flush(display);
    }
    generation++;
    observer = session;
    inspect_offer = inspect;
    callback = func;
    callback_data = user_data;
    return 1;
}

static void source_send(void *data, struct ext_data_control_source_v1 *src, const char *mime, int32_t fd) {
    (void) data; (void) mime;
    if (src != own_source || own_data == NULL) {
        close(fd);
        return;
    }
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        close(fd);
        return;
    }
    IoJob *job = calloc(1, sizeof *job);
    if (job == NULL) {
        close(fd);
        return;
    }
    job->fd = fd;
    job->kind = JOB_WRITE;
    job->payload = payload_ref(own_data);
    job_start(job, SINGULARITY_CLIPBOARD_OUT);
}

static void source_cancelled(void *data, struct ext_data_control_source_v1 *src) {
    (void) data;
    if (src == own_source) {
        own_source = NULL;
        payload_unref(own_data);
        own_data = NULL;
    }
    ext_data_control_source_v1_destroy(src);
}

static const struct ext_data_control_source_v1_listener source_listener = { source_send, source_cancelled };

void singularity_clipboard_offer(void *source, const char *mime) {
    ext_data_control_source_v1_offer(source, mime);
}

int singularity_clipboard_set(const char *mime, const uint8_t *data, size_t len, SingularityAdvertiseFunc advertise) {
    if (!ensure_globals() || device == NULL || mime == NULL || data == NULL) return 0;
    Payload *payload = payload_new(data, len);
    if (payload == NULL) return 0;
    struct ext_data_control_source_v1 *src = ext_data_control_manager_v1_create_data_source(manager);
    if (src == NULL) {
        payload_unref(payload);
        return 0;
    }
    ext_data_control_source_v1_add_listener(src, &source_listener, NULL);
    advertise(src, mime);
    if (own_source != NULL) ext_data_control_source_v1_destroy(own_source);
    payload_unref(own_data);
    own_source = src;
    own_data = payload;
    ext_data_control_device_v1_set_selection(device, src);
    wl_display_flush(display);
    return 1;
}

static int keymap_fd(size_t *size_out) {
    struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (ctx == NULL) return -1;
    struct xkb_rule_names names = { "evdev", "pc105", "us", "", "" };
    struct xkb_keymap *km = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (km == NULL) {
        xkb_context_unref(ctx);
        return -1;
    }
    char *str = xkb_keymap_get_as_string(km, XKB_KEYMAP_FORMAT_TEXT_V1);
    xkb_keymap_unref(km);
    xkb_context_unref(ctx);
    if (str == NULL) return -1;
    size_t size = strlen(str) + 1;
    int fd = memfd_create("singularity-paste-keymap", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, (off_t) size) < 0) {
        if (fd >= 0) close(fd);
        free(str);
        return -1;
    }
    void *map = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        close(fd);
        free(str);
        return -1;
    }
    memcpy(map, str, size);
    munmap(map, size);
    free(str);
    *size_out = size;
    return fd;
}

int singularity_clipboard_send_paste(void) {
    ensure_globals();
    if (display == NULL || vk_manager == NULL) return 0;
    if (vkbd == NULL) {
        struct wl_seat *seat = sinty_wayland_seat();
        if (seat == NULL) return 0;
        vkbd = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(vk_manager, seat);
    }
    size_t size = 0;
    int fd = keymap_fd(&size);
    if (fd < 0) return 0;
    zwp_virtual_keyboard_v1_keymap(vkbd, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, (uint32_t) size);
    close(fd);
    const uint32_t ctrl_mask = 1u << 2;
    zwp_virtual_keyboard_v1_key(vkbd, vk_time++, KEY_LEFTCTRL, WL_KEYBOARD_KEY_STATE_PRESSED);
    zwp_virtual_keyboard_v1_modifiers(vkbd, ctrl_mask, 0, 0, 0);
    zwp_virtual_keyboard_v1_key(vkbd, vk_time++, KEY_V, WL_KEYBOARD_KEY_STATE_PRESSED);
    zwp_virtual_keyboard_v1_key(vkbd, vk_time++, KEY_V, WL_KEYBOARD_KEY_STATE_RELEASED);
    zwp_virtual_keyboard_v1_key(vkbd, vk_time++, KEY_LEFTCTRL, WL_KEYBOARD_KEY_STATE_RELEASED);
    zwp_virtual_keyboard_v1_modifiers(vkbd, 0, 0, 0, 0);
    wl_display_flush(display);
    return 1;
}
