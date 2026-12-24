#define _GNU_SOURCE

#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROBE_BUFFER (1 << 4)
#define PROBE_BUFFER_LIST (1 << 5)
#define PROBE_EVENT_DOWNSTREAM (1 << 6)
#define PROBE_EVENT_UPSTREAM (1 << 7)
#define PROBE_DROP 0
#define PROBE_OK 1
#define EVENT_NUMBER(type) ((type) >> 8)
#define NUMBER_CAPS 50
#define NUMBER_RECONFIGURE 240

typedef struct {
    size_t type;
    int refcount;
    int lockstate;
    unsigned flags;
    void *copy;
    void *dispose;
    void *free;
    unsigned priv_uint;
    void *priv_pointer;
} mini_abi;

typedef struct {
    mini_abi mini;
    unsigned type;
} event_abi;

typedef struct {
    int type;
    unsigned long id;
    void *data;
} probe_abi;

typedef struct {
    void *pad;
    unsigned long probe;
    void *crop;
    void *size;
    int area[6];
    int fixed;
} region_crop;

typedef struct {
    void *pad;
    unsigned long probe;
    _Atomic int count;
} frame_counter;

static void *(*p_get_static_pad)(void *, const char *);
static unsigned long (*p_add_probe)(void *, int, int (*)(void *, probe_abi *, void *), void *, void (*)(void *));
static void (*p_remove_probe)(void *, unsigned long);
static void (*p_parse_caps)(void *, void **);
static void *(*p_caps_structure)(const void *, unsigned);
static int (*p_structure_int)(const void *, const char *, int *);
static unsigned (*p_list_length)(void *);
static void (*p_set_arg)(void *, const char *, const char *);
static void (*p_set)(void *, const char *, ...);
static void *(*p_ref)(void *);
static void (*p_unref)(void *);

static pthread_once_t loaded = PTHREAD_ONCE_INIT;
static int usable;

static int take(void *library, const char *name, void *slot) {
    *(void **)slot = dlsym(library, name);
    return *(void **)slot != NULL;
}

static void load(void) {
    void *core = dlopen("libgstreamer-1.0.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (core == NULL)
        return;
    usable = take(core, "gst_element_get_static_pad", &p_get_static_pad)
        && take(core, "gst_pad_add_probe", &p_add_probe)
        && take(core, "gst_pad_remove_probe", &p_remove_probe)
        && take(core, "gst_event_parse_caps", &p_parse_caps)
        && take(core, "gst_caps_get_structure", &p_caps_structure)
        && take(core, "gst_structure_get_int", &p_structure_int)
        && take(core, "gst_buffer_list_length", &p_list_length)
        && take(core, "gst_util_set_object_arg", &p_set_arg)
        && take(core, "g_object_set", &p_set)
        && take(core, "gst_object_ref", &p_ref)
        && take(core, "gst_object_unref", &p_unref);
}

static int ready(void) {
    pthread_once(&loaded, load);
    return usable;
}

static int within(double value, int low, int high) {
    if (value <= low)
        return low;
    return value >= high ? high : (int)value;
}

/* area: x, y, width and height of the region, then the logical size of the screen. */
void sinty_region_cut(int width, int height, const int *area, int *cut) {
    int left = 0, top = 0, right = 0, bottom = 0;
    if (area[2] > 0 && area[3] > 0 && area[4] > 0 && area[5] > 0) {
        double sx = (double)width / area[4];
        double sy = (double)height / area[5];
        left = within(floor(area[0] * sx), 0, width);
        top = within(floor(area[1] * sy), 0, height);
        right = width - within(ceil(((double)area[0] + area[2]) * sx), left, width);
        bottom = height - within(ceil(((double)area[1] + area[3]) * sy), top, height);
    }
    right += (width - left - right) % 2 != 0;
    bottom += (height - top - bottom) % 2 != 0;
    if (width - left - right < 2 || height - top - bottom < 2) {
        left = 0;
        top = 0;
        right = width % 2;
        bottom = height % 2;
    }
    cut[0] = left;
    cut[1] = top;
    cut[2] = right;
    cut[3] = bottom;
}

static void apply(region_crop *region, int width, int height) {
    int cut[4];
    sinty_region_cut(width, height, region->area, cut);
    p_set(region->crop, "left", cut[0], "top", cut[1], "right", cut[2], "bottom", cut[3], NULL);
    if (region->fixed)
        return;
    char caps[128];
    snprintf(caps, sizeof caps, "video/x-raw,width=%d,height=%d,pixel-aspect-ratio=1/1",
        width - cut[0] - cut[2], height - cut[1] - cut[3]);
    p_set_arg(region->size, "caps", caps);
    region->fixed = 1;
}

static int region_probe(void *pad, probe_abi *info, void *data) {
    region_crop *region = data;
    const event_abi *event = info->data;
    (void)pad;
    if (event == NULL)
        return PROBE_OK;
    if (EVENT_NUMBER(event->type) == NUMBER_RECONFIGURE)
        return PROBE_DROP;
    if (EVENT_NUMBER(event->type) != NUMBER_CAPS)
        return PROBE_OK;
    void *caps = NULL;
    int width = 0, height = 0;
    p_parse_caps(info->data, &caps);
    void *structure = caps == NULL ? NULL : p_caps_structure(caps, 0);
    if (structure != NULL && p_structure_int(structure, "width", &width)
        && p_structure_int(structure, "height", &height) && width > 0 && height > 0)
        apply(region, width, height);
    return PROBE_OK;
}

static void region_release(void *data) {
    region_crop *region = data;
    p_unref(region->crop);
    p_unref(region->size);
    free(region);
}

void *sinty_region_crop_new(void *crop, void *size, const int *area) {
    if (crop == NULL || size == NULL || !ready())
        return NULL;
    void *pad = p_get_static_pad(crop, "sink");
    if (pad == NULL)
        return NULL;
    region_crop *region = calloc(1, sizeof *region);
    if (region == NULL) {
        p_unref(pad);
        return NULL;
    }
    region->pad = pad;
    region->crop = p_ref(crop);
    region->size = p_ref(size);
    memcpy(region->area, area, sizeof region->area);
    region->probe = p_add_probe(pad, PROBE_EVENT_DOWNSTREAM | PROBE_EVENT_UPSTREAM, region_probe, region,
        region_release);
    return region;
}

void sinty_region_crop_free(region_crop *region) {
    void *pad = region->pad;
    p_remove_probe(pad, region->probe);
    p_unref(pad);
}

static int counter_probe(void *pad, probe_abi *info, void *data) {
    frame_counter *counter = data;
    (void)pad;
    int frames = info->type & PROBE_BUFFER_LIST ? (int)p_list_length(info->data) : 1;
    atomic_fetch_add(&counter->count, frames);
    return PROBE_OK;
}

void *sinty_frame_counter_new(void *element) {
    if (element == NULL || !ready())
        return NULL;
    void *pad = p_get_static_pad(element, "src");
    if (pad == NULL)
        return NULL;
    frame_counter *counter = calloc(1, sizeof *counter);
    if (counter == NULL) {
        p_unref(pad);
        return NULL;
    }
    counter->pad = pad;
    counter->probe = p_add_probe(pad, PROBE_BUFFER | PROBE_BUFFER_LIST, counter_probe, counter, free);
    return counter;
}

int sinty_frame_counter_count(frame_counter *counter) {
    return atomic_load(&counter->count);
}

void sinty_frame_counter_free(frame_counter *counter) {
    void *pad = counter->pad;
    p_remove_probe(pad, counter->probe);
    p_unref(pad);
}
