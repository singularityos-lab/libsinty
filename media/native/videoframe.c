#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    STATE_NULL = 1,
    STATE_PAUSED = 3,
    STATE_FAILURE = 0,
    TIME_FORMAT = 3,
    SEEK_FLAGS = 1 | 4,
    PLAY_FLAG_VIDEO = 1,
    MESSAGE_ERROR = 1 << 1,
    MESSAGE_ASYNC_DONE = 1 << 21
};

#define SECOND_NS INT64_C(1000000000)
#define STEP_TIMEOUT (UINT64_C(8) * UINT64_C(1000000000))

typedef struct {
    void *type;
    int32_t refcount;
    int32_t lockstate;
    uint32_t flags;
    void *copy;
    void *dispose;
    void *free;
    uint32_t priv_uint;
    void *priv_pointer;
} mini_object_abi;

typedef struct {
    mini_object_abi mini_object;
    int32_t type;
    uint64_t timestamp;
    void *src;
} message_abi;

typedef struct {
    int (*init_check)(int *, char ***, void **);
    void *(*factory_make)(const char *, const char *);
    void (*object_set)(void *, const char *, ...);
    void (*object_get)(void *, const char *, ...);
    void *(*object_ref_sink)(void *);
    void (*object_unref)(void *);
    void (*mini_object_unref)(void *);
    int (*set_state)(void *, int);
    int (*seek_simple)(void *, int, int, int64_t);
    int (*query_duration)(void *, int, int64_t *);
    void *(*get_bus)(void *);
    void *(*timed_pop_filtered)(void *, uint64_t, int);
    void *(*sample_get_buffer)(void *);
    void *(*sample_get_caps)(void *);
    size_t (*buffer_get_size)(void *);
    size_t (*buffer_extract)(void *, size_t, void *, size_t);
    void *(*caps_from_string)(const char *);
    void *(*caps_get_structure)(void *, unsigned);
    int (*structure_get_int)(void *, const char *, int *);
    void (*app_sink_set_caps)(void *, void *);
    void *(*app_sink_try_pull_preroll)(void *, uint64_t);
} frame_calls;

static frame_calls calls;
static int calls_ready;
static pthread_once_t calls_once = PTHREAD_ONCE_INIT;

static int find_call(void *library, const char *name, void *slot) {
    void *symbol = dlsym(library, name);
    memcpy(slot, &symbol, sizeof(symbol));
    return symbol != NULL;
}

static void load_calls(void) {
    void *core = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    void *app = dlopen("libgstapp-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (core == NULL || app == NULL)
        return;
    int found = 1;
    found &= find_call(core, "gst_init_check", &calls.init_check);
    found &= find_call(core, "gst_element_factory_make", &calls.factory_make);
    found &= find_call(core, "g_object_set", &calls.object_set);
    found &= find_call(core, "g_object_get", &calls.object_get);
    found &= find_call(core, "gst_object_ref_sink", &calls.object_ref_sink);
    found &= find_call(core, "gst_object_unref", &calls.object_unref);
    found &= find_call(core, "gst_mini_object_unref", &calls.mini_object_unref);
    found &= find_call(core, "gst_element_set_state", &calls.set_state);
    found &= find_call(core, "gst_element_seek_simple", &calls.seek_simple);
    found &= find_call(core, "gst_element_query_duration", &calls.query_duration);
    found &= find_call(core, "gst_element_get_bus", &calls.get_bus);
    found &= find_call(core, "gst_bus_timed_pop_filtered", &calls.timed_pop_filtered);
    found &= find_call(core, "gst_sample_get_buffer", &calls.sample_get_buffer);
    found &= find_call(core, "gst_sample_get_caps", &calls.sample_get_caps);
    found &= find_call(core, "gst_buffer_get_size", &calls.buffer_get_size);
    found &= find_call(core, "gst_buffer_extract", &calls.buffer_extract);
    found &= find_call(core, "gst_caps_from_string", &calls.caps_from_string);
    found &= find_call(core, "gst_caps_get_structure", &calls.caps_get_structure);
    found &= find_call(core, "gst_structure_get_int", &calls.structure_get_int);
    found &= find_call(app, "gst_app_sink_set_caps", &calls.app_sink_set_caps);
    found &= find_call(app, "gst_app_sink_try_pull_preroll", &calls.app_sink_try_pull_preroll);
    calls_ready = found && calls.init_check(NULL, NULL, NULL);
}

static int wait_paused(void *playbin) {
    void *bus = calls.get_bus(playbin);
    int reached = 0;
    for (;;) {
        message_abi *message = calls.timed_pop_filtered(bus, STEP_TIMEOUT, MESSAGE_ASYNC_DONE | MESSAGE_ERROR);
        if (message == NULL)
            break;
        int failed = message->type == MESSAGE_ERROR;
        int own = message->src == playbin;
        calls.mini_object_unref(message);
        if (failed)
            break;
        if (own) {
            reached = 1;
            break;
        }
    }
    calls.object_unref(bus);
    return reached;
}

static uint8_t *read_sample(void *sample, int32_t *width, int32_t *height, size_t *size) {
    void *caps = calls.sample_get_caps(sample);
    void *buffer = calls.sample_get_buffer(sample);
    void *structure = caps == NULL ? NULL : calls.caps_get_structure(caps, 0);
    int w = 0;
    int h = 0;
    if (buffer == NULL || structure == NULL || !calls.structure_get_int(structure, "width", &w)
        || !calls.structure_get_int(structure, "height", &h) || w <= 0 || h <= 0)
        return NULL;
    size_t length = calls.buffer_get_size(buffer);
    if (length < (size_t)w * (size_t)h * 4)
        return NULL;
    uint8_t *pixels = malloc(length);
    if (pixels == NULL)
        return NULL;
    *size = calls.buffer_extract(buffer, 0, pixels, length);
    *width = w;
    *height = h;
    return pixels;
}

uint8_t *sinty_media_grab_frame(const char *uri, int32_t *width, int32_t *height, size_t *size) {
    pthread_once(&calls_once, load_calls);
    if (!calls_ready)
        return NULL;
    void *playbin = calls.factory_make("playbin", NULL);
    void *sink = calls.factory_make("appsink", NULL);
    void *audio = calls.factory_make("fakesink", NULL);
    if (playbin == NULL || sink == NULL) {
        if (playbin != NULL)
            calls.object_unref(calls.object_ref_sink(playbin));
        if (sink != NULL)
            calls.object_unref(calls.object_ref_sink(sink));
        if (audio != NULL)
            calls.object_unref(calls.object_ref_sink(audio));
        return NULL;
    }
    calls.object_ref_sink(playbin);
    calls.object_ref_sink(sink);
    void *caps = calls.caps_from_string("video/x-raw,format=RGBA,pixel-aspect-ratio=1/1");
    calls.app_sink_set_caps(sink, caps);
    calls.mini_object_unref(caps);
    calls.object_set(sink, "sync", 0, NULL);
    calls.object_set(playbin, "video-sink", sink, NULL);
    if (audio != NULL)
        calls.object_set(playbin, "audio-sink", audio, NULL);
    calls.object_set(playbin, "flags", PLAY_FLAG_VIDEO, NULL);
    calls.object_set(playbin, "uri", uri, NULL);
    uint8_t *pixels = NULL;
    if (calls.set_state(playbin, STATE_PAUSED) != STATE_FAILURE && wait_paused(playbin)) {
        int tracks = 0;
        calls.object_get(playbin, "n-video", &tracks, NULL);
        if (tracks > 0) {
            int64_t duration = 0;
            int64_t target = 3 * SECOND_NS;
            if (calls.query_duration(playbin, TIME_FORMAT, &duration) && duration > 0)
                target = duration / 10;
            if (calls.seek_simple(playbin, TIME_FORMAT, SEEK_FLAGS, target))
                wait_paused(playbin);
            void *sample = calls.app_sink_try_pull_preroll(sink, STEP_TIMEOUT);
            if (sample != NULL) {
                pixels = read_sample(sample, width, height, size);
                calls.mini_object_unref(sample);
            }
        }
    }
    calls.set_state(playbin, STATE_NULL);
    calls.object_unref(sink);
    calls.object_unref(playbin);
    return pixels;
}
