#define _POSIX_C_SOURCE 200809L

#include "planes.h"

#include <linux/dma-buf.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#include "linux-dmabuf-v1-client-protocol.h"
#include "viewporter-client-protocol.h"

#define MAX_LAYERS 64
#define MAX_FORMATS 128
#define FOURCC(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 \
	| (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

struct globals {
	struct wl_display *display;
	struct wl_compositor *compositor;
	struct wl_subcompositor *subcompositor;
	struct wl_shm *shm;
	struct wp_viewporter *viewporter;
	struct zwp_linux_dmabuf_v1 *dmabuf;
	uint32_t formats[MAX_FORMATS];
	int format_count;
};

static struct globals globals;

struct held;

/* One way the guest looks at a buffer: its format, size and place. */
struct image {
	struct held *held;
	struct image *next;
	uint32_t format, width, height, stride, offset;
	struct wl_buffer *buffer;
	struct zwp_linux_buffer_params_v1 *params;
	bool copied;
	bool busy;
	bool shown;
};

struct held {
	struct planes *planes;
	struct held *next;
	uint32_t id;
	int fd;
	struct image *images;
};

struct layer {
	struct image *image;
	int32_t x, y;
};

struct slot {
	struct wl_surface *surface;
	struct wl_subsurface *subsurface;
	struct wp_viewport *viewport;
	int32_t x, y;
	bool mapped;
};

struct planes {
	uint64_t token;
	struct wl_surface *parent;
	int32_t x, y, width, height;
	double scale;
	struct held *held;
	struct layer layers[MAX_LAYERS];
	int layer_count;
	struct slot slots[MAX_LAYERS];
	int slot_count;
	struct wl_callback *frame;
	bool waiting;
	bool owed;
	uint32_t serial;
	int64_t since;
};

static int64_t
now_ms(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static struct planes *
from(uint64_t handle)
{
	return (struct planes *)(uintptr_t)handle;
}

static void
note_format(void *data, struct zwp_linux_dmabuf_v1 *dmabuf, uint32_t format)
{
	(void)data;
	(void)dmabuf;
	(void)format;
}

static void
note_modifier(void *data, struct zwp_linux_dmabuf_v1 *dmabuf, uint32_t format,
	uint32_t high, uint32_t low)
{
	struct globals *found = data;
	(void)dmabuf;
	if (high != 0 || low != 0 || found->format_count == MAX_FORMATS)
		return;
	found->formats[found->format_count++] = format;
}

static const struct zwp_linux_dmabuf_v1_listener dmabuf_listener = {
	.format = note_format,
	.modifier = note_modifier,
};

static void
add_global(void *data, struct wl_registry *registry, uint32_t name,
	const char *interface, uint32_t version)
{
	struct globals *found = data;
	if (strcmp(interface, wl_compositor_interface.name) == 0 && version >= 4) {
		found->compositor = wl_registry_bind(registry, name,
			&wl_compositor_interface, 4);
	} else if (strcmp(interface, wl_subcompositor_interface.name) == 0) {
		found->subcompositor = wl_registry_bind(registry, name,
			&wl_subcompositor_interface, 1);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		found->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, wp_viewporter_interface.name) == 0) {
		found->viewporter = wl_registry_bind(registry, name,
			&wp_viewporter_interface, 1);
	} else if (strcmp(interface, zwp_linux_dmabuf_v1_interface.name) == 0
			&& version >= 3) {
		found->dmabuf = wl_registry_bind(registry, name,
			&zwp_linux_dmabuf_v1_interface, 3);
		zwp_linux_dmabuf_v1_add_listener(found->dmabuf, &dmabuf_listener,
			found);
	}
}

static void
remove_global(void *data, struct wl_registry *registry, uint32_t name)
{
	(void)data;
	(void)registry;
	(void)name;
}

static const struct wl_registry_listener registry_listener = {
	.global = add_global,
	.global_remove = remove_global,
};

static void
follow_default_queue(void *proxy)
{
	if (proxy)
		wl_proxy_set_queue(proxy, NULL);
}

static bool
connected(void)
{
	struct wl_display *display =
		(struct wl_display *)(uintptr_t)sinty_remote_display_address();
	if (!display)
		return false;
	if (display == globals.display)
		return globals.compositor && globals.subcompositor;
	memset(&globals, 0, sizeof(globals));
	struct wl_event_queue *queue = wl_display_create_queue(display);
	if (!queue)
		return false;
	struct wl_display *wrapped = wl_proxy_create_wrapper(display);
	if (!wrapped) {
		wl_event_queue_destroy(queue);
		return false;
	}
	wl_proxy_set_queue((struct wl_proxy *)wrapped, queue);
	struct wl_registry *registry = wl_display_get_registry(wrapped);
	wl_proxy_wrapper_destroy(wrapped);
	wl_registry_add_listener(registry, &registry_listener, &globals);
	wl_display_roundtrip_queue(display, queue);
	wl_display_roundtrip_queue(display, queue);
	follow_default_queue(globals.compositor);
	follow_default_queue(globals.subcompositor);
	follow_default_queue(globals.shm);
	follow_default_queue(globals.viewporter);
	follow_default_queue(globals.dmabuf);
	wl_registry_destroy(registry);
	wl_event_queue_destroy(queue);
	globals.display = display;
	return globals.compositor && globals.subcompositor;
}

static void
apply(struct planes *planes);

static bool
free_again(struct planes *planes)
{
	for (struct held *held = planes->held; held; held = held->next) {
		for (struct image *image = held->images; image; image = image->next) {
			if (image->busy && !image->shown)
				return false;
		}
	}
	return true;
}

static void
answer(struct planes *planes)
{
	planes->owed = false;
	sinty_remote_planes_done(planes->token, planes->serial);
}

static void
settle(struct planes *planes)
{
	if (planes->owed && !planes->waiting && !planes->frame
			&& free_again(planes))
		answer(planes);
}

static void
buffer_released(void *data, struct wl_buffer *buffer)
{
	struct image *image = data;
	(void)buffer;
	image->busy = false;
	settle(image->held->planes);
}

static const struct wl_buffer_listener buffer_listener = {
	.release = buffer_released,
};

/* Shows the memory of the buffer as an ordinary shared one. The compositor
 * copies it to the graphics card, which it does for a card that cannot read
 * the memory of the guest by itself. */
static void
share_memory(struct image *image)
{
	struct stat status;
	uint64_t end = (uint64_t)image->offset
		+ (uint64_t)image->stride * image->height;
	image->copied = true;
	if (!globals.shm || fstat(image->held->fd, &status) != 0
			|| status.st_size <= 0 || status.st_size > INT32_MAX
			|| end > (uint64_t)status.st_size)
		return;
	uint32_t format = image->format;
	if (format == FOURCC('A', 'R', '2', '4'))
		format = WL_SHM_FORMAT_ARGB8888;
	if (format == FOURCC('X', 'R', '2', '4'))
		format = WL_SHM_FORMAT_XRGB8888;
	struct wl_shm_pool *pool = wl_shm_create_pool(globals.shm,
		image->held->fd, (int32_t)status.st_size);
	image->buffer = wl_shm_pool_create_buffer(pool, (int32_t)image->offset,
		(int32_t)image->width, (int32_t)image->height,
		(int32_t)image->stride, format);
	wl_shm_pool_destroy(pool);
	wl_buffer_add_listener(image->buffer, &buffer_listener, image);
}

static void
buffer_created(void *data, struct zwp_linux_buffer_params_v1 *params,
	struct wl_buffer *buffer)
{
	struct image *image = data;
	zwp_linux_buffer_params_v1_destroy(params);
	image->params = NULL;
	image->buffer = buffer;
	wl_buffer_add_listener(buffer, &buffer_listener, image);
	if (image->held->planes->waiting)
		apply(image->held->planes);
}

static void
buffer_failed(void *data, struct zwp_linux_buffer_params_v1 *params)
{
	struct image *image = data;
	zwp_linux_buffer_params_v1_destroy(params);
	image->params = NULL;
	share_memory(image);
	if (image->held->planes->waiting)
		apply(image->held->planes);
}

static const struct zwp_linux_buffer_params_v1_listener params_listener = {
	.created = buffer_created,
	.failed = buffer_failed,
};

static bool
importable(uint32_t format)
{
	if (!globals.dmabuf)
		return false;
	for (int i = 0; i < globals.format_count; i++) {
		if (globals.formats[i] == format)
			return true;
	}
	return false;
}

static void
make_buffer(struct image *image, bool plain)
{
	if (image->buffer || image->params || image->copied || !connected())
		return;
	if (plain || !importable(image->format)) {
		share_memory(image);
		return;
	}
	image->params = zwp_linux_dmabuf_v1_create_params(globals.dmabuf);
	zwp_linux_buffer_params_v1_add_listener(image->params, &params_listener,
		image);
	zwp_linux_buffer_params_v1_add(image->params, image->held->fd, 0,
		image->offset, image->stride, 0, 0);
	zwp_linux_buffer_params_v1_create(image->params, (int32_t)image->width,
		(int32_t)image->height, image->format, 0);
}

static struct held *
find(struct planes *planes, uint32_t id)
{
	for (struct held *held = planes->held; held; held = held->next) {
		if (held->id == id)
			return held;
	}
	return NULL;
}

static void
drop_images(struct held *held)
{
	struct planes *planes = held->planes;
	int kept = 0;
	for (int i = 0; i < planes->layer_count; i++) {
		if (planes->layers[i].image->held != held)
			planes->layers[kept++] = planes->layers[i];
	}
	planes->layer_count = kept;
	while (held->images) {
		struct image *image = held->images;
		held->images = image->next;
		if (image->params)
			zwp_linux_buffer_params_v1_destroy(image->params);
		if (image->buffer)
			wl_buffer_destroy(image->buffer);
		free(image);
	}
}

static void
discard(struct planes *planes, uint32_t id)
{
	for (struct held **at = &planes->held; *at; at = &(*at)->next) {
		struct held *held = *at;
		if (held->id != id)
			continue;
		*at = held->next;
		drop_images(held);
		close(held->fd);
		free(held);
		return;
	}
}

static void
clear_slot(struct slot *slot)
{
	if (slot->viewport)
		wp_viewport_destroy(slot->viewport);
	if (slot->subsurface)
		wl_subsurface_destroy(slot->subsurface);
	if (slot->surface)
		wl_surface_destroy(slot->surface);
	memset(slot, 0, sizeof(*slot));
}

static void
clear_slots(struct planes *planes)
{
	if (planes->frame)
		wl_callback_destroy(planes->frame);
	planes->frame = NULL;
	while (planes->slot_count > 0)
		clear_slot(&planes->slots[--planes->slot_count]);
	for (struct held *held = planes->held; held; held = held->next) {
		for (struct image *image = held->images; image; image = image->next)
			image->busy = false;
	}
}

static void
frame_shown(void *data, struct wl_callback *callback, uint32_t time)
{
	struct planes *planes = data;
	(void)time;
	wl_callback_destroy(callback);
	planes->frame = NULL;
	settle(planes);
}

static const struct wl_callback_listener frame_listener = {
	.done = frame_shown,
};

/* The part of a layer inside the window along one axis. A logical pixel is
 * shown only when the layer has all of it, so that nothing is stretched. */
struct extent {
	int32_t first, length;
	wl_fixed_t source, taken;
};

static struct extent
fit(int32_t start, uint32_t size, int32_t view, double scale)
{
	struct extent extent = {0};
	double begin = start > 0 ? start / scale : 0.0;
	double end = ((double)start + size) / scale;
	if (end > view)
		end = view;
	int32_t first = (int32_t)begin;
	if (first < begin - 0.001)
		first++;
	int32_t last = (int32_t)(end + 0.001);
	if (last <= first)
		return extent;
	wl_fixed_t limit = wl_fixed_from_int((int)size);
	extent.first = first;
	extent.source = wl_fixed_from_double(first * scale - start);
	extent.taken = wl_fixed_from_double((last - first) * scale);
	if (extent.source < 0)
		extent.source = 0;
	if (extent.source >= limit)
		return extent;
	if (extent.taken > limit - extent.source)
		extent.taken = limit - extent.source;
	if (extent.taken > 0)
		extent.length = last - first;
	return extent;
}

static bool
open_slot(struct planes *planes, struct slot *slot)
{
	slot->surface = wl_compositor_create_surface(globals.compositor);
	slot->subsurface = wl_subcompositor_get_subsurface(globals.subcompositor,
		slot->surface, planes->parent);
	wl_subsurface_set_desync(slot->subsurface);
	struct wl_region *nothing =
		wl_compositor_create_region(globals.compositor);
	wl_surface_set_input_region(slot->surface, nothing);
	wl_region_destroy(nothing);
	if (globals.viewporter)
		slot->viewport = wp_viewporter_get_viewport(globals.viewporter,
			slot->surface);
	slot->x = slot->y = INT32_MIN;
	return true;
}

static void
hide_slot(struct slot *slot)
{
	if (!slot->mapped)
		return;
	wl_surface_attach(slot->surface, NULL, 0, 0);
	wl_surface_commit(slot->surface);
	slot->mapped = false;
}

static bool
opaque(uint32_t format)
{
	return format == FOURCC('X', 'R', '2', '4')
		|| format == FOURCC('X', 'B', '2', '4');
}

/* Shows a layer in its slot. Returns whether the window has to commit for
 * the slot to move. */
static bool
show_layer(struct planes *planes, struct slot *slot, struct layer *layer)
{
	struct image *image = layer->image;
	struct extent across = fit(layer->x, image->width, planes->width,
		planes->scale);
	struct extent down = fit(layer->y, image->height, planes->height,
		planes->scale);
	if (across.length == 0 || down.length == 0) {
		hide_slot(slot);
		return false;
	}
	bool moved = false;
	int32_t x = planes->x + across.first;
	int32_t y = planes->y + down.first;
	if (slot->x != x || slot->y != y) {
		wl_subsurface_set_position(slot->subsurface, x, y);
		slot->x = x;
		slot->y = y;
		moved = true;
	}
	wl_surface_attach(slot->surface, image->buffer, 0, 0);
	wl_surface_damage_buffer(slot->surface, 0, 0, INT32_MAX, INT32_MAX);
	if (slot->viewport) {
		wp_viewport_set_source(slot->viewport, across.source, down.source,
			across.taken, down.taken);
		wp_viewport_set_destination(slot->viewport, across.length,
			down.length);
	}
	struct wl_region *region = NULL;
	if (opaque(image->format)) {
		region = wl_compositor_create_region(globals.compositor);
		wl_region_add(region, 0, 0, across.length, down.length);
	}
	wl_surface_set_opaque_region(slot->surface, region);
	if (region)
		wl_region_destroy(region);
	image->busy = true;
	image->shown = true;
	slot->mapped = true;
	return moved;
}

static bool
prepared(struct planes *planes)
{
	bool ready = true;
	for (int i = 0; i < planes->layer_count; i++) {
		struct image *image = planes->layers[i].image;
		make_buffer(image, image->held->id == UINT32_MAX);
		if (image->params)
			ready = false;
	}
	return ready;
}

static void
apply(struct planes *planes)
{
	if (!planes->parent || planes->width <= 0 || planes->height <= 0
			|| !connected())
		return;
	planes->waiting = !prepared(planes);
	if (planes->waiting)
		return;
	for (struct held *held = planes->held; held; held = held->next) {
		for (struct image *image = held->images; image; image = image->next)
			image->shown = false;
	}
	bool moved = false;
	int used = 0;
	struct slot *lead = NULL;
	for (int i = 0; i < planes->layer_count; i++) {
		if (!planes->layers[i].image->buffer)
			continue;
		struct slot *slot = &planes->slots[used];
		if (used == planes->slot_count) {
			open_slot(planes, slot);
			planes->slot_count++;
			moved = true;
		}
		if (show_layer(planes, slot, &planes->layers[i]))
			moved = true;
		if (slot->mapped && !lead) {
			lead = slot;
			if (planes->frame)
				wl_callback_destroy(planes->frame);
			planes->frame = wl_surface_frame(slot->surface);
			wl_callback_add_listener(planes->frame, &frame_listener,
				planes);
		}
		if (slot->mapped)
			wl_surface_commit(slot->surface);
		used++;
	}
	for (int i = used; i < planes->slot_count; i++)
		hide_slot(&planes->slots[i]);
	if (moved)
		wl_surface_commit(planes->parent);
	wl_display_flush(globals.display);
	if (!lead)
		settle(planes);
}

uint64_t
sinty_planes_new(uint64_t token)
{
	struct planes *planes = calloc(1, sizeof(*planes));
	if (!planes)
		return 0;
	planes->token = token;
	planes->scale = 1.0;
	return (uint64_t)(uintptr_t)planes;
}

void
sinty_planes_free(uint64_t handle)
{
	struct planes *planes = from(handle);
	if (!planes)
		return;
	clear_slots(planes);
	while (planes->held)
		discard(planes, planes->held->id);
	if (globals.display)
		wl_display_flush(globals.display);
	free(planes);
}

void
sinty_planes_attach(uint64_t handle, uint64_t surface)
{
	struct planes *planes = from(handle);
	struct wl_surface *parent = (struct wl_surface *)(uintptr_t)surface;
	if (!planes || planes->parent == parent)
		return;
	clear_slots(planes);
	planes->parent = parent;
	apply(planes);
}

void
sinty_planes_place(uint64_t handle, int32_t x, int32_t y, int32_t width,
	int32_t height, double scale)
{
	struct planes *planes = from(handle);
	if (!planes || scale <= 0.0)
		return;
	if (planes->x == x && planes->y == y && planes->width == width
			&& planes->height == height && planes->scale == scale)
		return;
	planes->x = x;
	planes->y = y;
	planes->width = width;
	planes->height = height;
	planes->scale = scale;
	apply(planes);
}

void
sinty_planes_buffer(uint64_t handle, uint32_t id, int32_t fd)
{
	struct planes *planes = from(handle);
	struct held *held = planes ? calloc(1, sizeof(*held)) : NULL;
	if (!held) {
		close(fd);
		return;
	}
	discard(planes, id);
	held->planes = planes;
	held->id = id;
	held->fd = fd;
	held->next = planes->held;
	planes->held = held;
}

void
sinty_planes_forget(uint64_t handle, uint32_t id)
{
	struct planes *planes = from(handle);
	if (!planes)
		return;
	discard(planes, id);
	settle(planes);
}

int32_t
sinty_planes_descriptor(uint64_t handle, uint32_t id)
{
	struct planes *planes = from(handle);
	struct held *held = planes ? find(planes, id) : NULL;
	return held ? held->fd : -1;
}

void
sinty_planes_begin(uint64_t handle, uint32_t serial, int32_t owed)
{
	struct planes *planes = from(handle);
	if (!planes)
		return;
	planes->layer_count = 0;
	planes->serial = serial;
	planes->owed = owed != 0;
	planes->since = now_ms();
}

void
sinty_planes_layer(uint64_t handle, uint32_t id, uint32_t format, int32_t x,
	int32_t y, uint32_t width, uint32_t height, uint32_t stride,
	uint32_t offset)
{
	struct planes *planes = from(handle);
	struct held *held = planes ? find(planes, id) : NULL;
	if (!held || width == 0 || height == 0 || width > 16384 || height > 16384
			|| planes->layer_count == MAX_LAYERS)
		return;
	struct image *image = held->images;
	while (image && (image->format != format || image->width != width
			|| image->height != height || image->stride != stride
			|| image->offset != offset))
		image = image->next;
	if (!image) {
		image = calloc(1, sizeof(*image));
		if (!image)
			return;
		image->held = held;
		image->format = format;
		image->width = width;
		image->height = height;
		image->stride = stride;
		image->offset = offset;
		image->next = held->images;
		held->images = image;
	}
	planes->layers[planes->layer_count++] = (struct layer){image, x, y};
}

void
sinty_planes_present(uint64_t handle)
{
	struct planes *planes = from(handle);
	if (planes)
		apply(planes);
}

int32_t
sinty_planes_late(uint64_t handle, uint32_t patience)
{
	struct planes *planes = from(handle);
	if (!planes || !planes->owed)
		return 0;
	if (now_ms() - planes->since < (int64_t)patience)
		return 1;
	answer(planes);
	return 0;
}

void
sinty_planes_sync(int32_t fd, uint64_t flags)
{
	struct dma_buf_sync sync = {.flags = flags};
	(void)ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync);
}
