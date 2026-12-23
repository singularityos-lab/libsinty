#define _GNU_SOURCE

#include <dlfcn.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PROBE_BUFFER (1 << 4)
#define PROBE_EVENT_DOWNSTREAM (1 << 6)
#define PROBE_DROP 0
#define PROBE_OK 1
#define FORMAT_TIME 3
#define EVENT_NUMBER(type) ((type) >> 8)
#define NUMBER_FLUSH_STOP 20
#define NUMBER_SEGMENT 70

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
    void *pool;
    uint64_t pts;
    uint64_t dts;
    uint64_t duration;
} buffer_abi;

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
    int flags;
    double rate;
    double applied_rate;
    int format;
    uint64_t rest[13];
} segment_abi;

typedef struct {
    size_t type;
    uint64_t data[2];
} value_abi;

typedef struct {
    uint32_t domain;
    int code;
    char *message;
} error_abi;

typedef struct {
    unsigned n_values;
    value_abi *values;
} value_array_abi;

typedef struct {
    void *pad;
    unsigned long probe;
    atomic_int paused;
    _Atomic int64_t offset;
} audio_gate;

typedef struct {
    void *pad;
    unsigned long probe;
    pthread_mutex_t lock;
    segment_abi segment;
    int64_t position;
} audio_tracker;

typedef struct {
    void *element;
    unsigned long handler;
    _Atomic uint64_t bytes;
} audio_meter;

static void *(*p_get_static_pad)(void *, const char *);
static unsigned long (*p_add_probe)(void *, int, int (*)(void *, probe_abi *, void *), void *, void (*)(void *));
static void (*p_remove_probe)(void *, unsigned long);
static int (*p_send_event)(void *, void *);
static void *(*p_event_new_eos)(void);
static void (*p_event_copy_segment)(void *, void *);
static void (*p_segment_init)(void *, int);
static uint64_t (*p_to_stream_time)(const void *, int, uint64_t);
static void *(*p_make_writable)(void *);
static size_t (*p_buffer_size)(void *);
static void (*p_unref)(void *);
static void *(*p_ref)(void *);
static void *(*p_get_clock)(void *);
static uint64_t (*p_clock_time)(void *);
static uint64_t (*p_base_time)(void *);
static const void *(*p_message_structure)(void *);
static const value_abi *(*p_structure_value)(const void *, const char *);
static int (*p_structure_uint64)(const void *, const char *, uint64_t *);
static void *(*p_value_boxed)(const value_abi *);
static double (*p_value_double)(const value_abi *);
static unsigned long (*p_connect)(void *, const char *, void (*)(void), void *, void (*)(void *, void *), int);
static void (*p_disconnect)(void *, unsigned long);
static void (*p_parse_error)(void *, error_abi **, char **);
static const char *(*p_quark_name)(uint32_t);
static void (*p_error_free)(error_abi *);
static void (*p_free)(void *);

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
        && take(core, "gst_pad_send_event", &p_send_event)
        && take(core, "gst_event_new_eos", &p_event_new_eos)
        && take(core, "gst_event_copy_segment", &p_event_copy_segment)
        && take(core, "gst_segment_init", &p_segment_init)
        && take(core, "gst_segment_to_stream_time", &p_to_stream_time)
        && take(core, "gst_mini_object_make_writable", &p_make_writable)
        && take(core, "gst_buffer_get_size", &p_buffer_size)
        && take(core, "gst_object_unref", &p_unref)
        && take(core, "gst_object_ref", &p_ref)
        && take(core, "gst_element_get_clock", &p_get_clock)
        && take(core, "gst_clock_get_time", &p_clock_time)
        && take(core, "gst_element_get_base_time", &p_base_time)
        && take(core, "gst_message_get_structure", &p_message_structure)
        && take(core, "gst_structure_get_value", &p_structure_value)
        && take(core, "gst_structure_get_uint64", &p_structure_uint64)
        && take(core, "g_value_get_boxed", &p_value_boxed)
        && take(core, "g_value_get_double", &p_value_double)
        && take(core, "g_signal_connect_data", &p_connect)
        && take(core, "g_signal_handler_disconnect", &p_disconnect)
        && take(core, "gst_message_parse_error", &p_parse_error)
        && take(core, "g_quark_to_string", &p_quark_name)
        && take(core, "g_error_free", &p_error_free)
        && take(core, "g_free", &p_free);
}

static int ready(void) {
    pthread_once(&loaded, load);
    return usable;
}

static uint64_t earlier(uint64_t time, int64_t offset) {
    if (time == UINT64_MAX)
        return time;
    return time > (uint64_t)offset ? time - (uint64_t)offset : 0;
}

static int gate_probe(void *pad, probe_abi *info, void *data) {
    audio_gate *gate = data;
    (void)pad;
    if (atomic_load(&gate->paused))
        return PROBE_DROP;
    int64_t offset = atomic_load(&gate->offset);
    if (offset > 0) {
        buffer_abi *buffer = p_make_writable(info->data);
        buffer->pts = earlier(buffer->pts, offset);
        buffer->dts = earlier(buffer->dts, offset);
        info->data = buffer;
    }
    return PROBE_OK;
}

void *sinty_audio_gate_new(void *element) {
    if (element == NULL || !ready())
        return NULL;
    void *pad = p_get_static_pad(element, "sink");
    if (pad == NULL)
        return NULL;
    audio_gate *gate = calloc(1, sizeof *gate);
    if (gate == NULL) {
        p_unref(pad);
        return NULL;
    }
    gate->pad = pad;
    gate->probe = p_add_probe(pad, PROBE_BUFFER, gate_probe, gate, free);
    return gate;
}

void sinty_audio_gate_pause(audio_gate *gate, int paused) {
    atomic_store(&gate->paused, paused);
}

void sinty_audio_gate_shift(audio_gate *gate, int64_t offset) {
    atomic_fetch_add(&gate->offset, offset);
}

int sinty_audio_gate_end(audio_gate *gate) {
    return p_send_event(gate->pad, p_event_new_eos());
}

void sinty_audio_gate_free(audio_gate *gate) {
    void *pad = gate->pad;
    p_remove_probe(pad, gate->probe);
    p_unref(pad);
}

static int tracker_probe(void *pad, probe_abi *info, void *data) {
    audio_tracker *tracker = data;
    (void)pad;
    if (info->data == NULL)
        return PROBE_OK;
    pthread_mutex_lock(&tracker->lock);
    if (info->type & PROBE_BUFFER) {
        const buffer_abi *buffer = info->data;
        if (buffer->pts != UINT64_MAX && tracker->segment.format == FORMAT_TIME) {
            uint64_t time = p_to_stream_time(&tracker->segment, FORMAT_TIME, buffer->pts);
            if (time != UINT64_MAX)
                tracker->position = (int64_t)time;
        }
    } else {
        const event_abi *event = info->data;
        if (EVENT_NUMBER(event->type) == NUMBER_SEGMENT)
            p_event_copy_segment(info->data, &tracker->segment);
        else if (EVENT_NUMBER(event->type) == NUMBER_FLUSH_STOP)
            tracker->position = -1;
    }
    pthread_mutex_unlock(&tracker->lock);
    return PROBE_OK;
}

static void tracker_destroy(void *data) {
    audio_tracker *tracker = data;
    pthread_mutex_destroy(&tracker->lock);
    free(tracker);
}

void *sinty_audio_tracker_new(void *element) {
    if (element == NULL || !ready())
        return NULL;
    void *pad = p_get_static_pad(element, "sink");
    if (pad == NULL)
        return NULL;
    audio_tracker *tracker = calloc(1, sizeof *tracker);
    if (tracker == NULL) {
        p_unref(pad);
        return NULL;
    }
    pthread_mutex_init(&tracker->lock, NULL);
    p_segment_init(&tracker->segment, 0);
    tracker->position = -1;
    tracker->pad = pad;
    tracker->probe = p_add_probe(pad, PROBE_BUFFER | PROBE_EVENT_DOWNSTREAM, tracker_probe, tracker, tracker_destroy);
    return tracker;
}

int64_t sinty_audio_tracker_position(audio_tracker *tracker) {
    pthread_mutex_lock(&tracker->lock);
    int64_t position = tracker->position;
    pthread_mutex_unlock(&tracker->lock);
    return position;
}

void sinty_audio_tracker_reset(audio_tracker *tracker) {
    pthread_mutex_lock(&tracker->lock);
    tracker->position = -1;
    pthread_mutex_unlock(&tracker->lock);
}

void sinty_audio_tracker_free(audio_tracker *tracker) {
    void *pad = tracker->pad;
    p_remove_probe(pad, tracker->probe);
    p_unref(pad);
}

int64_t sinty_audio_running_time(void *pipeline) {
    if (!ready())
        return 0;
    void *clock = p_get_clock(pipeline);
    if (clock == NULL)
        return 0;
    int64_t time = (int64_t)(p_clock_time(clock) - p_base_time(pipeline));
    p_unref(clock);
    return time;
}

static double loudest_channel(const void *structure, const char *field) {
    double loudest = -700.0;
    const value_abi *value = p_structure_value(structure, field);
    const value_array_abi *channels = value != NULL ? p_value_boxed(value) : NULL;
    if (channels == NULL)
        return loudest;
    for (unsigned index = 0; index < channels->n_values; index++) {
        double level = p_value_double(&channels->values[index]);
        if (level > loudest)
            loudest = level;
    }
    return loudest;
}

int sinty_audio_level(void *message, int64_t *end, double *peak, double *rms) {
    if (!ready())
        return 0;
    const void *structure = p_message_structure(message);
    if (structure == NULL)
        return 0;
    uint64_t running = 0;
    uint64_t duration = 0;
    p_structure_uint64(structure, "running-time", &running);
    p_structure_uint64(structure, "duration", &duration);
    *end = (int64_t)(running + duration);
    *peak = loudest_channel(structure, "peak");
    *rms = loudest_channel(structure, "rms");
    return 1;
}

static void meter_handoff(void *element, void *buffer, void *data) {
    audio_meter *meter = data;
    (void)element;
    atomic_fetch_add(&meter->bytes, p_buffer_size(buffer));
}

static void meter_destroy(void *data, void *closure) {
    (void)closure;
    free(data);
}

void *sinty_audio_meter_new(void *element) {
    if (element == NULL || !ready())
        return NULL;
    audio_meter *meter = calloc(1, sizeof *meter);
    if (meter == NULL)
        return NULL;
    meter->element = p_ref(element);
    meter->handler = p_connect(element, "handoff", (void (*)(void))meter_handoff, meter, meter_destroy, 0);
    return meter;
}

uint64_t sinty_audio_meter_bytes(audio_meter *meter) {
    return atomic_load(&meter->bytes);
}

void sinty_audio_meter_free(audio_meter *meter) {
    void *element = meter->element;
    p_disconnect(element, meter->handler);
    p_unref(element);
}

/* 0 other, 1 core, 2 library, 3 resource, 4 stream. The message must be an error. */
int32_t sinty_audio_error_domain(void *message) {
    static const char *const names[] = { "gst-core-error-quark", "gst-library-error-quark", "gst-resource-error-quark", "gst-stream-error-quark" };
    error_abi *problem = NULL;
    char *debug = NULL;
    int32_t domain = 0;
    if (message == NULL || !ready())
        return 0;
    p_parse_error(message, &problem, &debug);
    if (problem != NULL) {
        const char *name = p_quark_name(problem->domain);
        for (int32_t index = 0; name != NULL && index < 4; index++) {
            if (strcmp(name, names[index]) == 0)
                domain = index + 1;
        }
        p_error_free(problem);
    }
    p_free(debug);
    return domain;
}
