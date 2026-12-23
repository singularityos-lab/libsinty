#define _GNU_SOURCE

#include <dlfcn.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/eventfd.h>
#include <unistd.h>

#define TYPE_INT64 (10 << 2)
#define TYPE_DOUBLE (15 << 2)
#define TYPE_STRING (16 << 2)

typedef struct {
    size_t type;
    uint64_t data[2];
} value_abi;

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
    uint64_t timestamp;
    void *src;
    uint32_t seqnum;
} bus_message_abi;

typedef struct {
    mini_abi mini;
    void *pool;
    uint64_t pts;
    uint64_t dts;
    uint64_t duration;
    uint64_t offset;
    uint64_t offset_end;
} buffer_abi;

typedef struct {
    void *memory;
    int flags;
    uint8_t *data;
    size_t size;
    size_t maxsize;
    void *user_data[4];
    void *reserved[4];
} map_abi;

typedef struct {
    uint32_t domain;
    int code;
    char *message;
} problem_abi;

typedef struct {
    int fd;
    unsigned short events;
    unsigned short revents;
} bus_poll_abi;


typedef struct list_abi {
    void *data;
    struct list_abi *next;
    struct list_abi *prev;
} list_abi;

typedef struct {
    void (*eos)(void *, void *);
    int (*new_preroll)(void *, void *);
    int (*new_sample)(void *, void *);
    int (*new_event)(void *, void *);
    int (*propose_allocation)(void *, void *, void *);
    void *reserved[2];
} sink_callbacks_abi;

#define CORE_SYMBOLS(X) \
    X(void *, gst_parse_launch, (const char *, problem_abi **)) \
    X(void *, gst_parse_bin_from_description, (const char *, int, problem_abi **)) \
    X(void *, gst_element_factory_make, (const char *, const char *)) \
    X(void *, gst_element_factory_find, (const char *)) \
    X(void *, gst_element_get_factory, (void *)) \
    X(const char *, gst_element_factory_get_metadata, (void *, const char *)) \
    X(void *, gst_pipeline_new, (const char *)) \
    X(void *, gst_bin_new, (const char *)) \
    X(void *, gst_bin_get_by_name, (void *, const char *)) \
    X(int, gst_bin_add, (void *, void *)) \
    X(int, gst_bin_remove, (void *, void *)) \
    X(int, gst_element_link, (void *, void *)) \
    X(int, gst_element_link_pads, (void *, const char *, void *, const char *)) \
    X(int, gst_element_sync_state_with_parent, (void *)) \
    X(int, gst_element_set_state, (void *, int)) \
    X(int, gst_element_get_state, (void *, int *, int *, uint64_t)) \
    X(int, gst_element_query_position, (void *, int, int64_t *)) \
    X(int, gst_element_query_duration, (void *, int, int64_t *)) \
    X(int, gst_element_query, (void *, void *)) \
    X(void *, gst_query_new_buffering, (int)) \
    X(void, gst_query_parse_buffering_range, (void *, int *, int64_t *, int64_t *, int64_t *)) \
    X(void *, gst_query_new_latency, (void)) \
    X(void, gst_query_parse_latency, (void *, int *, uint64_t *, uint64_t *)) \
    X(int, gst_element_seek, (void *, double, int, int, int, int64_t, int, int64_t)) \
    X(int, gst_element_send_event, (void *, void *)) \
    X(void *, gst_event_new_eos, (void)) \
    X(void *, gst_event_new_seek, (double, int, int, int, int64_t, int, int64_t)) \
    X(int, gst_pad_send_event, (void *, void *)) \
    X(void *, gst_element_get_bus, (void *)) \
    X(void, gst_bus_get_pollfd, (void *, bus_poll_abi *)) \
    X(void *, gst_bus_timed_pop, (void *, uint64_t)) \
    X(const char *, gst_message_type_get_name, (unsigned)) \
    X(void, gst_message_parse_error, (void *, problem_abi **, char **)) \
    X(void, gst_message_parse_warning, (void *, problem_abi **, char **)) \
    X(void, gst_message_parse_buffering, (void *, int *)) \
    X(void, gst_message_parse_state_changed, (void *, int *, int *, int *)) \
    X(void, gst_message_parse_tag, (void *, void **)) \
    X(const void *, gst_message_get_structure, (void *)) \
    X(const char *, gst_structure_get_name, (const void *)) \
    X(const value_abi *, gst_structure_get_value, (const void *, const char *)) \
    X(void *, gst_structure_new_empty, (const char *)) \
    X(void, gst_structure_set_value, (void *, const char *, const value_abi *)) \
    X(void, gst_structure_free, (void *)) \
    X(int, gst_structure_n_fields, (const void *)) \
    X(int, gst_structure_get_int, (const void *, const char *, int *)) \
    X(int, gst_structure_get_fraction, (const void *, const char *, int *, int *)) \
    X(char *, gst_value_serialize, (const value_abi *)) \
    X(int, gst_value_deserialize, (value_abi *, const char *)) \
    X(void, gst_util_set_object_arg, (void *, const char *, const char *)) \
    X(int, gst_object_has_as_ancestor, (void *, void *)) \
    X(char *, gst_object_get_name, (void *)) \
    X(int, gst_object_set_name, (void *, const char *)) \
    X(void *, gst_object_ref, (void *)) \
    X(void *, gst_object_ref_sink, (void *)) \
    X(void, gst_object_unref, (void *)) \
    X(void *, gst_mini_object_ref, (void *)) \
    X(void, gst_mini_object_unref, (void *)) \
    X(void *, gst_caps_from_string, (const char *)) \
    X(char *, gst_caps_to_string, (void *)) \
    X(unsigned, gst_caps_get_size, (void *)) \
    X(void *, gst_caps_get_structure, (void *, unsigned)) \
    X(void *, gst_element_get_static_pad, (void *, const char *)) \
    X(void *, gst_pad_get_current_caps, (void *)) \
    X(void *, gst_pad_query_caps, (void *, void *)) \
    X(int, gst_pad_is_linked, (void *)) \
    X(int, gst_pad_link, (void *, void *)) \
    X(void *, gst_buffer_new_allocate, (void *, size_t, void *)) \
    X(size_t, gst_buffer_get_size, (void *)) \
    X(size_t, gst_buffer_fill, (void *, size_t, const void *, size_t)) \
    X(size_t, gst_buffer_memset, (void *, size_t, uint8_t, size_t)) \
    X(int, gst_buffer_map, (void *, map_abi *, int)) \
    X(void, gst_buffer_unmap, (void *, map_abi *)) \
    X(void *, gst_buffer_copy_region, (void *, int, size_t, size_t)) \
    X(void *, gst_sample_get_buffer, (void *)) \
    X(void *, gst_sample_get_caps, (void *)) \
    X(void *, gst_sample_get_segment, (void *)) \
    X(uint64_t, gst_segment_to_stream_time, (const void *, int, uint64_t)) \
    X(uint64_t, gst_segment_to_running_time, (const void *, int, uint64_t)) \
    X(int, gst_segment_clip, (const void *, int, uint64_t, uint64_t, uint64_t *, uint64_t *)) \
    X(int, gst_tag_list_n_tags, (const void *)) \
    X(const char *, gst_tag_list_nth_tag_name, (const void *, unsigned)) \
    X(unsigned, gst_tag_list_get_tag_size, (const void *, const char *)) \
    X(const value_abi *, gst_tag_list_get_value_index, (const void *, const char *, unsigned)) \
    X(int, gst_tag_list_get_sample_index, (const void *, const char *, unsigned, void **)) \
    X(size_t, gst_tag_get_type, (const char *)) \
    X(void, gst_tag_setter_add_tag_value, (void *, int, const char *, const value_abi *)) \
    X(size_t, gst_tag_setter_get_type, (void)) \
    X(void *, gst_registry_lookup_feature, (void *, const char *)) \
    X(void, gst_plugin_feature_set_rank, (void *, unsigned)) \
    X(void *, gst_registry_get, (void)) \
    X(list_abi *, gst_registry_get_feature_list_by_plugin, (void *, const char *)) \
    X(void, gst_plugin_feature_list_free, (list_abi *)) \
    X(void *, gst_device_monitor_new, (void)) \
    X(unsigned, gst_device_monitor_add_filter, (void *, const char *, void *)) \
    X(int, gst_device_monitor_start, (void *)) \
    X(void, gst_device_monitor_stop, (void *)) \
    X(void *, gst_device_monitor_get_bus, (void *)) \
    X(list_abi *, gst_device_monitor_get_devices, (void *)) \
    X(char *, gst_device_get_display_name, (void *)) \
    X(char *, gst_device_get_device_class, (void *)) \
    X(void *, gst_device_get_properties, (void *)) \
    X(void *, gst_device_create_element, (void *, const char *)) \
    X(value_abi *, g_value_init, (value_abi *, size_t)) \
    X(void, g_value_unset, (value_abi *)) \
    X(int64_t, g_value_get_int64, (const value_abi *)) \
    X(double, g_value_get_double, (const value_abi *)) \
    X(const char *, g_value_get_string, (const value_abi *)) \
    X(void, g_value_set_string, (value_abi *, const char *)) \
    X(void, g_object_get_property, (void *, const char *, value_abi *)) \
    X(void *, g_object_class_find_property, (void *, const char *)) \
    X(unsigned long, g_signal_connect_data, (void *, const char *, void (*)(void), void *, void (*)(void *, void *), int)) \
    X(void, g_signal_handler_disconnect, (void *, unsigned long)) \
    X(void, g_signal_emit_by_name, (void *, const char *, ...)) \
    X(void, g_object_set, (void *, const char *, ...)) \
    X(void, g_object_get, (void *, const char *, ...)) \
    X(int, g_type_check_instance_is_a, (void *, size_t)) \
    X(void, g_list_free, (list_abi *)) \
    X(void, g_error_free, (problem_abi *)) \
    X(void, g_free, (void *))

#define APP_SYMBOLS(X) \
    X(int, gst_app_src_push_buffer, (void *, void *)) \
    X(int, gst_app_src_end_of_stream, (void *)) \
    X(void *, gst_app_sink_try_pull_sample, (void *, uint64_t)) \
    X(void *, gst_app_sink_try_pull_preroll, (void *, uint64_t)) \
    X(int, gst_app_sink_is_eos, (void *)) \
    X(void, gst_app_sink_set_callbacks, (void *, sink_callbacks_abi *, void *, void (*)(void *)))

#define PBUTILS_SYMBOLS(X) \
    X(void *, gst_discoverer_new, (uint64_t, problem_abi **)) \
    X(void *, gst_discoverer_discover_uri, (void *, const char *, problem_abi **)) \
    X(int, gst_discoverer_info_get_result, (void *)) \
    X(uint64_t, gst_discoverer_info_get_duration, (void *)) \
    X(int, gst_discoverer_info_get_seekable, (void *)) \
    X(const void *, gst_discoverer_info_get_tags, (void *)) \
    X(void *, gst_discoverer_info_get_stream_info, (void *)) \
    X(list_abi *, gst_discoverer_info_get_video_streams, (void *)) \
    X(list_abi *, gst_discoverer_info_get_audio_streams, (void *)) \
    X(list_abi *, gst_discoverer_info_get_subtitle_streams, (void *)) \
    X(void, gst_discoverer_stream_info_list_free, (list_abi *)) \
    X(void *, gst_discoverer_stream_info_get_caps, (void *)) \
    X(const void *, gst_discoverer_stream_info_get_tags, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_width, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_height, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_depth, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_framerate_num, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_framerate_denom, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_par_num, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_par_denom, (void *)) \
    X(unsigned, gst_discoverer_video_info_get_bitrate, (void *)) \
    X(int, gst_discoverer_video_info_is_image, (void *)) \
    X(int, gst_discoverer_video_info_is_interlaced, (void *)) \
    X(unsigned, gst_discoverer_audio_info_get_channels, (void *)) \
    X(unsigned, gst_discoverer_audio_info_get_sample_rate, (void *)) \
    X(unsigned, gst_discoverer_audio_info_get_depth, (void *)) \
    X(unsigned, gst_discoverer_audio_info_get_bitrate, (void *)) \
    X(const char *, gst_discoverer_audio_info_get_language, (void *)) \
    X(char *, gst_pb_utils_get_codec_description, (void *))

#define DECLARE_SYMBOL(result, name, arguments) static result(*p_##name) arguments;
CORE_SYMBOLS(DECLARE_SYMBOL)
APP_SYMBOLS(DECLARE_SYMBOL)
PBUTILS_SYMBOLS(DECLARE_SYMBOL)
#undef DECLARE_SYMBOL

int sinty_media_available(void);

static __thread char *last_problem;

static int bind_symbol(void *library, const char *name, void *slot) {
    void *symbol = library == NULL ? NULL : dlsym(library, name);
    memcpy(slot, &symbol, sizeof(symbol));
    return symbol != NULL;
}

static int core_bound;
static int utilities_bound;

static void bind_core(void) {
    void *core = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    void *app = dlopen("libgstapp-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    int found = 1;
#define BIND_SYMBOL(result, name, arguments) found &= bind_symbol(core, #name, &p_##name);
    CORE_SYMBOLS(BIND_SYMBOL)
#undef BIND_SYMBOL
#define BIND_SYMBOL(result, name, arguments) found &= bind_symbol(app, #name, &p_##name);
    APP_SYMBOLS(BIND_SYMBOL)
#undef BIND_SYMBOL
    core_bound = found;
    void *utilities = dlopen("libgstpbutils-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    found = 1;
#define BIND_SYMBOL(result, name, arguments) found &= bind_symbol(utilities, #name, &p_##name);
    PBUTILS_SYMBOLS(BIND_SYMBOL)
#undef BIND_SYMBOL
    utilities_bound = found;
}

static int core_ready(void) {
    static int state;
    static int guard;
    if (__atomic_load_n(&state, __ATOMIC_ACQUIRE) != 0)
        return core_bound;
    while (__atomic_exchange_n(&guard, 1, __ATOMIC_ACQUIRE))
        usleep(200);
    if (state == 0) {
        if (sinty_media_available())
            bind_core();
        __atomic_store_n(&state, 1, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&guard, 0, __ATOMIC_RELEASE);
    return core_bound;
}

static void keep_problem(const char *message) {
    free(last_problem);
    last_problem = strdup(message == NULL ? "" : message);
}

static void take_problem(problem_abi *problem, const char *fallback) {
    keep_problem(problem != NULL && problem->message != NULL ? problem->message : fallback);
    if (problem != NULL)
        p_g_error_free(problem);
}

static char *take_glib_text(char *value) {
    if (value == NULL)
        return NULL;
    char *copy = strdup(value);
    p_g_free(value);
    return copy;
}

const char *sinty_gst_problem(void) {
    return last_problem == NULL ? "" : last_problem;
}

int sinty_gst_ready(void) {
    return core_ready();
}

int sinty_gst_has_library(const char *name) {
    void *library = dlopen(name, RTLD_LAZY | RTLD_LOCAL);
    if (library != NULL)
        dlclose(library);
    return library != NULL;
}

void *sinty_gst_memory(size_t size) {
    return malloc(size);
}

/* Elements. */

void *sinty_gst_parse(const char *description, int as_bin) {
    if (!core_ready()) {
        keep_problem("GStreamer is not available.");
        return NULL;
    }
    problem_abi *problem = NULL;
    void *element = as_bin
        ? p_gst_parse_bin_from_description(description, 1, &problem)
        : p_gst_parse_launch(description, &problem);
    if (problem != NULL) {
        take_problem(problem, "");
        if (element != NULL)
            p_gst_object_unref(p_gst_object_ref_sink(element));
        return NULL;
    }
    return element == NULL ? NULL : p_gst_object_ref_sink(element);
}

void *sinty_gst_make(const char *factory, const char *name) {
    if (!core_ready())
        return NULL;
    void *element = p_gst_element_factory_make(factory, *name == '\0' ? NULL : name);
    return element == NULL ? NULL : p_gst_object_ref_sink(element);
}

void *sinty_gst_pipeline(const char *name) {
    if (!core_ready())
        return NULL;
    return p_gst_object_ref_sink(p_gst_pipeline_new(*name == '\0' ? NULL : name));
}

void *sinty_gst_bin(const char *name) {
    if (!core_ready())
        return NULL;
    return p_gst_object_ref_sink(p_gst_bin_new(*name == '\0' ? NULL : name));
}

int sinty_gst_has_element(const char *factory) {
    if (!core_ready())
        return 0;
    void *found = p_gst_element_factory_find(factory);
    if (found == NULL)
        return 0;
    p_gst_object_unref(found);
    return 1;
}

void sinty_gst_silence_plugin(const char *plugin) {
    if (!core_ready())
        return;
    list_abi *features = p_gst_registry_get_feature_list_by_plugin(p_gst_registry_get(), plugin);
    for (list_abi *item = features; item != NULL; item = item->next)
        p_gst_plugin_feature_set_rank(item->data, 0);
    p_gst_plugin_feature_list_free(features);
}

int sinty_gst_set_rank(const char *factory, unsigned rank) {
    if (!core_ready())
        return 0;
    void *feature = p_gst_registry_lookup_feature(p_gst_registry_get(), factory);
    if (feature == NULL)
        return 0;
    p_gst_plugin_feature_set_rank(feature, rank);
    p_gst_object_unref(feature);
    return 1;
}

void *sinty_gst_ref(void *object) {
    return p_gst_object_ref(object);
}

void sinty_gst_unref(void *object) {
    p_gst_object_unref(object);
}

void sinty_gst_mini_unref(void *object) {
    p_gst_mini_object_unref(object);
}

void *sinty_gst_mini_ref(void *object) {
    return p_gst_mini_object_ref(object);
}

void *sinty_gst_find(void *bin, const char *name) {
    return p_gst_bin_get_by_name(bin, name);
}

int sinty_gst_add(void *bin, void *element) {
    return p_gst_bin_add(bin, element);
}

int sinty_gst_remove(void *bin, void *element) {
    return p_gst_bin_remove(bin, element);
}

int sinty_gst_link(void *source, void *target) {
    return p_gst_element_link(source, target);
}

int sinty_gst_link_pads(void *source, const char *source_pad, void *target, const char *target_pad) {
    return p_gst_element_link_pads(source, *source_pad == '\0' ? NULL : source_pad, target, *target_pad == '\0' ? NULL : target_pad);
}

int sinty_gst_sync_state(void *element) {
    return p_gst_element_sync_state_with_parent(element);
}

char *sinty_gst_name(void *object) {
    return take_glib_text(p_gst_object_get_name(object));
}

int sinty_gst_rename(void *object, const char *name) {
    return p_gst_object_set_name(object, name);
}

char *sinty_gst_factory_metadata(void *element, const char *key) {
    void *factory = p_gst_element_get_factory(element);
    if (factory == NULL)
        return NULL;
    const char *found = p_gst_element_factory_get_metadata(factory, key);
    return found == NULL ? NULL : strdup(found);
}

/* Properties. */

typedef struct {
    void *type_class;
    const char *name;
    int flags;
    size_t value_type;
} param_spec_abi;

static void *property_of(void *object, const char *name) {
    return p_g_object_class_find_property(*(void **)object, name);
}

int sinty_gst_has_property(void *object, const char *name) {
    return property_of(object, name) != NULL;
}

int sinty_gst_set_text(void *object, const char *name, const char *value) {
    if (property_of(object, name) == NULL)
        return 0;
    p_gst_util_set_object_arg(object, name, value);
    return 1;
}

int sinty_gst_set_string(void *object, const char *name, const char *value) {
    const param_spec_abi *spec = property_of(object, name);
    if (spec == NULL)
        return 0;
    if (spec->value_type == TYPE_STRING)
        p_g_object_set(object, name, value, NULL);
    else
        p_gst_util_set_object_arg(object, name, value);
    return 1;
}

int sinty_gst_set_object(void *object, const char *name, void *value) {
    if (property_of(object, name) == NULL)
        return 0;
    p_g_object_set(object, name, value, NULL);
    return 1;
}

static int read_property(void *object, const char *name, size_t type, value_abi *value) {
    if (property_of(object, name) == NULL)
        return 0;
    memset(value, 0, sizeof(*value));
    p_g_value_init(value, type);
    p_g_object_get_property(object, name, value);
    return 1;
}

int sinty_gst_get_whole(void *object, const char *name, int64_t *out) {
    value_abi value;
    if (!read_property(object, name, TYPE_INT64, &value))
        return 0;
    *out = p_g_value_get_int64(&value);
    p_g_value_unset(&value);
    return 1;
}

int sinty_gst_get_real(void *object, const char *name, double *out) {
    value_abi value;
    if (!read_property(object, name, TYPE_DOUBLE, &value))
        return 0;
    *out = p_g_value_get_double(&value);
    p_g_value_unset(&value);
    return 1;
}

char *sinty_gst_get_text(void *object, const char *name) {
    value_abi value;
    if (!read_property(object, name, TYPE_STRING, &value))
        return NULL;
    const char *found = p_g_value_get_string(&value);
    char *copy = found == NULL ? NULL : strdup(found);
    p_g_value_unset(&value);
    return copy;
}

void *sinty_gst_get_sample(void *object, const char *name) {
    void *sample = NULL;
    if (property_of(object, name) == NULL)
        return NULL;
    p_g_object_get(object, name, &sample, NULL);
    return sample;
}

void *sinty_gst_get_element(void *object, const char *name) {
    void *element = NULL;
    if (property_of(object, name) == NULL)
        return NULL;
    p_g_object_get(object, name, &element, NULL);
    return element;
}

int sinty_gst_emit(void *object, const char *signal) {
    p_g_signal_emit_by_name(object, signal, NULL);
    return 1;
}

void *sinty_gst_track_tags(void *object, const char *signal, int index) {
    void *tags = NULL;
    p_g_signal_emit_by_name(object, signal, index, &tags);
    return tags;
}

/* State, clock and seeking. */

int sinty_gst_set_state(void *element, int state) {
    return p_gst_element_set_state(element, state);
}

int sinty_gst_wait_state(void *element, uint64_t timeout, int *state) {
    int pending = 0;
    return p_gst_element_get_state(element, state, &pending, timeout);
}

int sinty_gst_query(void *element, int duration, int64_t *value) {
    return duration ? p_gst_element_query_duration(element, 3, value) : p_gst_element_query_position(element, 3, value);
}

double sinty_gst_buffered(void *element) {
    void *query = p_gst_query_new_buffering(5);
    double fraction = -1;
    if (p_gst_element_query(element, query)) {
        int format = 0;
        int64_t start = 0, stop = -1, total = 0;
        p_gst_query_parse_buffering_range(query, &format, &start, &stop, &total);
        if (format == 5 && stop >= 0) {
            fraction = (double)stop / 1000000.0;
            if (fraction > 1)
                fraction = 1;
        }
    }
    p_gst_mini_object_unref(query);
    return fraction;
}

int64_t sinty_gst_latency(void *element) {
    void *query = p_gst_query_new_latency();
    int64_t latency = -1;
    if (p_gst_element_query(element, query)) {
        int live = 0;
        uint64_t least = 0, most = 0;
        p_gst_query_parse_latency(query, &live, &least, &most);
        latency = (int64_t)least;
    }
    p_gst_mini_object_unref(query);
    return latency;
}

int sinty_gst_seek(void *element, double rate, int flags, int64_t start, int64_t stop) {
    return p_gst_element_seek(element, rate, 3, flags, 1, start, stop < 0 ? 0 : 1, stop);
}

int sinty_gst_seek_pad(void *element, const char *name, double rate, int flags, int64_t start, int64_t stop) {
    void *pad = p_gst_element_get_static_pad(element, name);
    if (pad == NULL)
        return 0;
    int done = p_gst_pad_send_event(pad, p_gst_event_new_seek(rate, 3, flags, 1, start, stop < 0 ? 0 : 1, stop));
    p_gst_object_unref(pad);
    return done;
}

int sinty_gst_send_eos(void *element) {
    return p_gst_element_send_event(element, p_gst_event_new_eos());
}

/* Bus messages. */

int sinty_gst_bus_fd(void *bus) {
    bus_poll_abi descriptor = { -1, 0, 0 };
    p_gst_bus_get_pollfd(bus, &descriptor);
    return descriptor.fd;
}

void *sinty_gst_bus(void *element) {
    return p_gst_element_get_bus(element);
}

void *sinty_gst_bus_pop(void *bus, uint64_t timeout) {
    return p_gst_bus_timed_pop(bus, timeout);
}

const char *sinty_gst_message_kind(const bus_message_abi *message) {
    const char *name = p_gst_message_type_get_name(message->type);
    return name == NULL ? "" : name;
}

int sinty_gst_message_from(const bus_message_abi *message, void *ancestor) {
    if (message->src == NULL)
        return 0;
    return message->src == ancestor || p_gst_object_has_as_ancestor(message->src, ancestor);
}

char *sinty_gst_message_source(const bus_message_abi *message) {
    return message->src == NULL ? NULL : take_glib_text(p_gst_object_get_name(message->src));
}

char *sinty_gst_message_problem(void *message, int warning, char **debug_text, int *code) {
    problem_abi *problem = NULL;
    char *debug = NULL;
    if (warning)
        p_gst_message_parse_warning(message, &problem, &debug);
    else
        p_gst_message_parse_error(message, &problem, &debug);
    char *text = strdup(problem != NULL && problem->message != NULL ? problem->message : "");
    *code = problem == NULL ? 0 : problem->code;
    *debug_text = take_glib_text(debug);
    if (problem != NULL)
        p_g_error_free(problem);
    return text;
}

int sinty_gst_message_percent(void *message) {
    int percent = 0;
    p_gst_message_parse_buffering(message, &percent);
    return percent;
}

int sinty_gst_message_states(void *message, int *previous, int *current) {
    int pending = 0;
    p_gst_message_parse_state_changed(message, previous, current, &pending);
    return pending;
}

void *sinty_gst_message_tags(void *message) {
    void *tags = NULL;
    p_gst_message_parse_tag(message, &tags);
    return tags;
}

static char *structure_field(const void *structure, const char *field) {
    if (structure == NULL)
        return NULL;
    const value_abi *value = p_gst_structure_get_value(structure, field);
    if (value == NULL)
        return NULL;
    if (value->type == TYPE_STRING) {
        const char *found = p_g_value_get_string(value);
        return found == NULL ? NULL : strdup(found);
    }
    return take_glib_text(p_gst_value_serialize(value));
}

char *sinty_gst_message_field(void *message, const char *field) {
    const void *structure = p_gst_message_get_structure(message);
    if (structure == NULL)
        return NULL;
    if (*field == '\0')
        return strdup(p_gst_structure_get_name(structure));
    return structure_field(structure, field);
}

/* Application sources and sinks. */


int sinty_gst_push(void *source, const uint8_t *data, size_t size, uint64_t pts, uint64_t duration) {
    void *buffer = p_gst_buffer_new_allocate(NULL, size, NULL);
    if (buffer == NULL)
        return -5;
    if (data != NULL)
        p_gst_buffer_fill(buffer, 0, data, size);
    else
        p_gst_buffer_memset(buffer, 0, 0, size);
    buffer_abi *header = buffer;
    header->pts = pts;
    header->dts = UINT64_MAX;
    header->duration = duration;
    return p_gst_app_src_push_buffer(source, buffer);
}

int sinty_gst_push_sample(void *source, void *sample, size_t offset, size_t size, uint64_t pts, uint64_t duration) {
    void *held = p_gst_sample_get_buffer(sample);
    if (held == NULL)
        return -5;
    /* Flags, memory and, for a whole buffer, its metadata. */
    int parts = size == SIZE_MAX ? 1 | 4 | 8 : 1 | 8;
    buffer_abi *copy = p_gst_buffer_copy_region(held, parts, offset, size);
    if (copy == NULL)
        return -5;
    copy->pts = pts;
    copy->dts = UINT64_MAX;
    copy->duration = duration;
    return p_gst_app_src_push_buffer(source, copy);
}

int sinty_gst_push_end(void *source) {
    return p_gst_app_src_end_of_stream(source);
}

void *sinty_gst_pull(void *sink, uint64_t timeout, int preroll) {
    return preroll ? p_gst_app_sink_try_pull_preroll(sink, timeout) : p_gst_app_sink_try_pull_sample(sink, timeout);
}

int sinty_gst_sink_ended(void *sink) {
    return p_gst_app_sink_is_eos(sink);
}

static void raise_event(void *data) {
    uint64_t one = 1;
    ssize_t written = write((int)(intptr_t)data, &one, sizeof(one));
    (void)written;
}

static void sink_ended(void *sink, void *data) {
    (void)sink;
    raise_event(data);
}

static int sink_received(void *sink, void *data) {
    (void)sink;
    raise_event(data);
    return 0;
}

static void close_event(void *data) {
    close((int)(intptr_t)data);
}

int sinty_gst_sink_watch(void *sink) {
    int descriptor = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (descriptor < 0)
        return -1;
    int written = dup(descriptor);
    if (written < 0) {
        close(descriptor);
        return -1;
    }
    sink_callbacks_abi callbacks;
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.eos = sink_ended;
    callbacks.new_preroll = sink_received;
    callbacks.new_sample = sink_received;
    p_gst_app_sink_set_callbacks(sink, &callbacks, (void *)(intptr_t)written, close_event);
    return descriptor;
}

void sinty_gst_event_clear(int descriptor) {
    uint64_t count = 0;
    ssize_t found = read(descriptor, &count, sizeof(count));
    (void)found;
}

void sinty_gst_event_close(int descriptor) {
    close(descriptor);
}

/* Samples. */

size_t sinty_gst_sample_size(void *sample) {
    void *buffer = p_gst_sample_get_buffer(sample);
    return buffer == NULL ? 0 : p_gst_buffer_get_size(buffer);
}

int sinty_gst_sample_times(void *sample, uint64_t *pts, uint64_t *duration) {
    const buffer_abi *buffer = p_gst_sample_get_buffer(sample);
    if (buffer == NULL)
        return 0;
    *pts = buffer->pts;
    *duration = buffer->duration;
    return 1;
}

int sinty_gst_sample_delta(void *sample) {
    const buffer_abi *buffer = p_gst_sample_get_buffer(sample);
    return buffer != NULL && (buffer->mini.flags & (1u << 13)) != 0;
}

int sinty_gst_sample_clip(void *sample, uint64_t start, uint64_t stop, uint64_t *clipped_start, uint64_t *clipped_stop) {
    const void *segment = p_gst_sample_get_segment(sample);
    return segment != NULL && p_gst_segment_clip(segment, 3, start, stop, clipped_start, clipped_stop);
}

uint64_t sinty_gst_sample_time(void *sample, uint64_t time, int stream) {
    const void *segment = p_gst_sample_get_segment(sample);
    if (segment == NULL)
        return UINT64_MAX;
    return stream ? p_gst_segment_to_stream_time(segment, 3, time) : p_gst_segment_to_running_time(segment, 3, time);
}

int sinty_gst_sample_picture(void *sample, int32_t *width, int32_t *height, int32_t *rate_num, int32_t *rate_den) {
    void *caps = p_gst_sample_get_caps(sample);
    if (caps == NULL || p_gst_caps_get_size(caps) == 0)
        return 0;
    void *structure = p_gst_caps_get_structure(caps, 0);
    p_gst_structure_get_fraction(structure, "framerate", rate_num, rate_den);
    return p_gst_structure_get_int(structure, "width", width) && p_gst_structure_get_int(structure, "height", height);
}

char *sinty_gst_sample_caps(void *sample) {
    void *caps = p_gst_sample_get_caps(sample);
    return caps == NULL ? NULL : take_glib_text(p_gst_caps_to_string(caps));
}

char *sinty_gst_sample_field(void *sample, const char *field) {
    void *caps = p_gst_sample_get_caps(sample);
    if (caps == NULL || p_gst_caps_get_size(caps) == 0)
        return NULL;
    void *structure = p_gst_caps_get_structure(caps, 0);
    return *field == '\0' ? strdup(p_gst_structure_get_name(structure)) : structure_field(structure, field);
}

void *sinty_gst_sample_map(void *sample, const uint8_t **data, size_t *size) {
    void *buffer = p_gst_sample_get_buffer(sample);
    map_abi *map = buffer == NULL ? NULL : calloc(1, sizeof(*map));
    if (map == NULL)
        return NULL;
    if (!p_gst_buffer_map(buffer, map, 1)) {
        free(map);
        return NULL;
    }
    *data = map->data;
    *size = map->size;
    return map;
}

void sinty_gst_sample_unmap(void *sample, void *map) {
    p_gst_buffer_unmap(p_gst_sample_get_buffer(sample), map);
    free(map);
}

/* Links the first video and the first audio pad of a decoder to their branches, everything else to a fakesink. */

typedef struct {
    void *pipeline;
    void *video;
    void *audio;
    int video_linked;
    int audio_linked;
} pad_routes;

static void free_routes(void *data, void *closure) {
    (void)closure;
    pad_routes *routes = data;
    if (routes->video != NULL)
        p_gst_object_unref(routes->video);
    if (routes->audio != NULL)
        p_gst_object_unref(routes->audio);
    free(routes);
}

static void route_pad(void *decoder, void *pad, void *data) {
    (void)decoder;
    pad_routes *routes = data;
    void *caps = p_gst_pad_get_current_caps(pad);
    if (caps == NULL)
        caps = p_gst_pad_query_caps(pad, NULL);
    const char *name = caps != NULL && p_gst_caps_get_size(caps) > 0 ? p_gst_structure_get_name(p_gst_caps_get_structure(caps, 0)) : "";
    void *target = NULL;
    if (strncmp(name, "video/", 6) == 0 && routes->video != NULL && !__atomic_exchange_n(&routes->video_linked, 1, __ATOMIC_ACQ_REL))
        target = routes->video;
    else if (strncmp(name, "audio/", 6) == 0 && routes->audio != NULL && !__atomic_exchange_n(&routes->audio_linked, 1, __ATOMIC_ACQ_REL))
        target = routes->audio;
    if (target == NULL) {
        target = p_gst_element_factory_make("fakesink", NULL);
        if (target != NULL) {
            p_g_object_set(target, "sync", 0, NULL);
            p_gst_bin_add(routes->pipeline, target);
            p_gst_element_sync_state_with_parent(target);
        }
    }
    void *entry = target == NULL ? NULL : p_gst_element_get_static_pad(target, "sink");
    if (entry != NULL) {
        if (!p_gst_pad_is_linked(entry))
            p_gst_pad_link(pad, entry);
        p_gst_object_unref(entry);
    }
    if (caps != NULL)
        p_gst_mini_object_unref(caps);
}

int sinty_gst_route(void *pipeline, void *decoder, void *video, void *audio) {
    pad_routes *routes = calloc(1, sizeof(*routes));
    if (routes == NULL)
        return 0;
    routes->pipeline = pipeline;
    routes->video = video == NULL ? NULL : p_gst_object_ref(video);
    routes->audio = audio == NULL ? NULL : p_gst_object_ref(audio);
    return p_g_signal_connect_data(decoder, "pad-added", (void (*)(void))route_pad, routes, free_routes, 0) != 0;
}

/* Request headers of network sources. */

typedef struct {
    char *names[32];
    char *values[32];
    int count;
} source_headers;

static void free_headers(void *data, void *closure) {
    (void)closure;
    source_headers *headers = data;
    for (int i = 0; i < headers->count; i++) {
        free(headers->names[i]);
        free(headers->values[i]);
    }
    free(headers);
}

static void apply_headers(void *player, void *source, void *data) {
    (void)player;
    source_headers *headers = data;
    void *extra = p_gst_structure_new_empty("extra-headers");
    for (int i = 0; i < headers->count; i++) {
        if (strcasecmp(headers->names[i], "user-agent") == 0 && property_of(source, "user-agent") != NULL) {
            p_g_object_set(source, "user-agent", headers->values[i], NULL);
            continue;
        }
        value_abi value;
        memset(&value, 0, sizeof(value));
        p_g_value_init(&value, TYPE_STRING);
        p_g_value_set_string(&value, headers->values[i]);
        p_gst_structure_set_value(extra, headers->names[i], &value);
        p_g_value_unset(&value);
    }
    if (property_of(source, "extra-headers") != NULL && p_gst_structure_n_fields(extra) > 0)
        p_g_object_set(source, "extra-headers", extra, NULL);
    p_gst_structure_free(extra);
}

static char *next_line(const char **at) {
    size_t length = strcspn(*at, "\n");
    char *line = strndup(*at, length);
    *at += length + ((*at)[length] == '\n');
    return line;
}

uint64_t sinty_gst_set_headers(void *element, uint64_t previous, const char *pairs) {
    if (previous != 0)
        p_g_signal_handler_disconnect(element, previous);
    if (*pairs == '\0')
        return 0;
    source_headers *headers = calloc(1, sizeof(*headers));
    if (headers == NULL)
        return 0;
    while (*pairs != '\0' && headers->count < 32) {
        headers->names[headers->count] = next_line(&pairs);
        headers->values[headers->count] = next_line(&pairs);
        headers->count++;
    }
    return p_g_signal_connect_data(element, "source-setup", (void (*)(void))apply_headers, headers, free_headers, 0);
}

/* Tags. */

int sinty_gst_tags_count(void *tags) {
    return p_gst_tag_list_n_tags(tags);
}

const char *sinty_gst_tags_name(void *tags, int index) {
    return p_gst_tag_list_nth_tag_name(tags, index);
}

int sinty_gst_tags_values(void *tags, const char *tag) {
    return (int)p_gst_tag_list_get_tag_size(tags, tag);
}

char *sinty_gst_tags_text(void *tags, const char *tag, int index) {
    const value_abi *value = p_gst_tag_list_get_value_index(tags, tag, index);
    if (value == NULL)
        return NULL;
    if (value->type == TYPE_STRING) {
        const char *found = p_g_value_get_string(value);
        return found == NULL ? NULL : strdup(found);
    }
    return take_glib_text(p_gst_value_serialize(value));
}

void *sinty_gst_tags_sample(void *tags, const char *tag, int index) {
    void *sample = NULL;
    p_gst_tag_list_get_sample_index(tags, tag, index, &sample);
    return sample;
}

int sinty_gst_add_tag(void *element, const char *tag, const char *text, int append) {
    if (!p_g_type_check_instance_is_a(element, p_gst_tag_setter_get_type()))
        return 0;
    size_t type = p_gst_tag_get_type(tag);
    if (type == 0)
        return 0;
    value_abi value;
    memset(&value, 0, sizeof(value));
    p_g_value_init(&value, type);
    int parsed = 1;
    if (type == TYPE_STRING)
        p_g_value_set_string(&value, text);
    else
        parsed = p_gst_value_deserialize(&value, text);
    if (parsed)
        p_gst_tag_setter_add_tag_value(element, append ? 3 : 2, tag, &value);
    p_g_value_unset(&value);
    return parsed;
}

/* Media files. */

typedef struct {
    void *info;
    list_abi *streams[3];
} probed_media;

void *sinty_gst_discover(const char *uri, uint64_t timeout) {
    if (!core_ready() || !utilities_bound) {
        keep_problem("GStreamer is not available.");
        return NULL;
    }
    problem_abi *problem = NULL;
    void *discoverer = p_gst_discoverer_new(timeout, &problem);
    if (discoverer == NULL) {
        take_problem(problem, "GStreamer is not available.");
        return NULL;
    }
    void *info = p_gst_discoverer_discover_uri(discoverer, uri, &problem);
    p_gst_object_unref(discoverer);
    if (info == NULL || problem != NULL) {
        take_problem(problem, "");
        if (info != NULL)
            p_gst_object_unref(info);
        return NULL;
    }
    probed_media *media = calloc(1, sizeof(*media));
    media->info = info;
    media->streams[0] = p_gst_discoverer_info_get_video_streams(info);
    media->streams[1] = p_gst_discoverer_info_get_audio_streams(info);
    media->streams[2] = p_gst_discoverer_info_get_subtitle_streams(info);
    return media;
}

void sinty_gst_probe_free(probed_media *media) {
    for (int i = 0; i < 3; i++)
        if (media->streams[i] != NULL)
            p_gst_discoverer_stream_info_list_free(media->streams[i]);
    p_gst_object_unref(media->info);
    free(media);
}

int64_t sinty_gst_probe_fact(probed_media *media, int which) {
    if (which == 0)
        return p_gst_discoverer_info_get_result(media->info);
    if (which == 1)
        return (int64_t)p_gst_discoverer_info_get_duration(media->info);
    return p_gst_discoverer_info_get_seekable(media->info);
}

int sinty_gst_probe_count(probed_media *media, int kind) {
    int count = 0;
    for (list_abi *at = media->streams[kind]; at != NULL; at = at->next)
        count++;
    return count;
}

static void *probed_stream(probed_media *media, int kind, int index) {
    list_abi *at = media->streams[kind];
    while (at != NULL && index-- > 0)
        at = at->next;
    return at == NULL ? NULL : at->data;
}

int64_t sinty_gst_probe_video(probed_media *media, int index, int which) {
    void *stream = probed_stream(media, 0, index);
    if (stream == NULL)
        return 0;
    switch (which) {
        case 0: return p_gst_discoverer_video_info_get_width(stream);
        case 1: return p_gst_discoverer_video_info_get_height(stream);
        case 2: return p_gst_discoverer_video_info_get_framerate_num(stream);
        case 3: return p_gst_discoverer_video_info_get_framerate_denom(stream);
        case 4: return p_gst_discoverer_video_info_get_par_num(stream);
        case 5: return p_gst_discoverer_video_info_get_par_denom(stream);
        case 6: return p_gst_discoverer_video_info_get_bitrate(stream);
        case 7: return p_gst_discoverer_video_info_is_image(stream);
        case 8: return p_gst_discoverer_video_info_get_depth(stream);
        case 9: return p_gst_discoverer_video_info_is_interlaced(stream);
        default: return 0;
    }
}

int64_t sinty_gst_probe_audio(probed_media *media, int index, int which) {
    void *stream = probed_stream(media, 1, index);
    if (stream == NULL)
        return 0;
    switch (which) {
        case 0: return p_gst_discoverer_audio_info_get_channels(stream);
        case 1: return p_gst_discoverer_audio_info_get_sample_rate(stream);
        case 2: return p_gst_discoverer_audio_info_get_bitrate(stream);
        case 3: return p_gst_discoverer_audio_info_get_depth(stream);
        default: return 0;
    }
}

char *sinty_gst_probe_language(probed_media *media, int index) {
    void *stream = probed_stream(media, 1, index);
    const char *found = stream == NULL ? NULL : p_gst_discoverer_audio_info_get_language(stream);
    return found == NULL ? NULL : strdup(found);
}

char *sinty_gst_probe_caps(probed_media *media, int kind, int index, int described) {
    void *stream = kind < 0 ? p_gst_discoverer_info_get_stream_info(media->info) : probed_stream(media, kind, index);
    if (stream == NULL)
        return NULL;
    void *caps = p_gst_discoverer_stream_info_get_caps(stream);
    char *text = NULL;
    if (caps != NULL) {
        text = take_glib_text(described ? p_gst_pb_utils_get_codec_description(caps) : p_gst_caps_to_string(caps));
        p_gst_mini_object_unref(caps);
    }
    if (kind < 0)
        p_gst_object_unref(stream);
    return text;
}

void *sinty_gst_probe_tags(probed_media *media, int kind, int index) {
    const void *tags = NULL;
    if (kind < 0) {
        tags = p_gst_discoverer_info_get_tags(media->info);
    } else {
        void *stream = probed_stream(media, kind, index);
        tags = stream == NULL ? NULL : p_gst_discoverer_stream_info_get_tags(stream);
    }
    return tags == NULL ? NULL : p_gst_mini_object_ref((void *)tags);
}

/* Capture devices. */

void *sinty_gst_monitor(void) {
    return core_ready() ? p_gst_object_ref_sink(p_gst_device_monitor_new()) : NULL;
}

void sinty_gst_monitor_filter(void *monitor, const char *classes, const char *caps_text) {
    void *caps = *caps_text == '\0' ? NULL : p_gst_caps_from_string(caps_text);
    p_gst_device_monitor_add_filter(monitor, classes, caps);
    if (caps != NULL)
        p_gst_mini_object_unref(caps);
}

int sinty_gst_monitor_start(void *monitor) {
    return p_gst_device_monitor_start(monitor);
}

void sinty_gst_monitor_stop(void *monitor) {
    p_gst_device_monitor_stop(monitor);
}

void *sinty_gst_monitor_bus(void *monitor) {
    return p_gst_device_monitor_get_bus(monitor);
}

int sinty_gst_monitor_devices(void *monitor, void **out, int capacity) {
    list_abi *devices = p_gst_device_monitor_get_devices(monitor);
    int count = 0;
    for (list_abi *at = devices; at != NULL; at = at->next) {
        if (count < capacity)
            out[count++] = at->data;
        else
            p_gst_object_unref(at->data);
    }
    p_g_list_free(devices);
    return count;
}

char *sinty_gst_device_name(void *device) {
    return take_glib_text(p_gst_device_get_display_name(device));
}

char *sinty_gst_device_class(void *device) {
    return take_glib_text(p_gst_device_get_device_class(device));
}

char *sinty_gst_device_field(void *device, const char *field) {
    void *properties = p_gst_device_get_properties(device);
    if (properties == NULL)
        return NULL;
    char *found = structure_field(properties, field);
    p_gst_structure_free(properties);
    return found;
}

void *sinty_gst_device_element(void *device, const char *name) {
    void *element = p_gst_device_create_element(device, name);
    return element == NULL ? NULL : p_gst_object_ref_sink(element);
}

/* Loudest values of a mono F32LE stream, one per group of samples. */
typedef struct {
    atomic_int owners;
    int64_t count;
    int64_t group;
    int64_t next;
    float peaks[];
} waveform_store;

void *sinty_gst_waveform_new(int64_t count, int64_t group) {
    if (count < 1 || group < 1)
        return NULL;
    waveform_store *store = calloc(1, sizeof(*store) + (size_t)count * sizeof(float));
    if (store == NULL)
        return NULL;
    atomic_init(&store->owners, 1);
    store->count = count;
    store->group = group;
    return store;
}

void *sinty_gst_waveform_share(void *data) {
    waveform_store *store = data;
    atomic_fetch_add(&store->owners, 1);
    return data;
}

void sinty_gst_waveform_free(void *data) {
    waveform_store *store = data;
    if (atomic_fetch_sub(&store->owners, 1) == 1)
        free(store);
}

void sinty_gst_waveform_add(void *data, void *sample, int64_t rate) {
    waveform_store *store = data;
    const uint8_t *bytes = NULL;
    size_t size = 0;
    uint64_t pts = UINT64_MAX;
    uint64_t duration = 0;
    if (sinty_gst_sample_times(sample, &pts, &duration) && pts != UINT64_MAX)
        store->next = (int64_t)(pts / 1000u * (uint64_t)rate / 1000000u);
    void *map = sinty_gst_sample_map(sample, &bytes, &size);
    if (map == NULL)
        return;
    int64_t total = (int64_t)(size / sizeof(float));
    for (int64_t i = 0; i < total; i++) {
        int64_t slot = (store->next + i) / store->group;
        if (slot >= store->count)
            break;
        float value;
        memcpy(&value, bytes + (size_t)i * sizeof(float), sizeof(value));
        if (value < 0)
            value = -value;
        if (value > store->peaks[slot])
            store->peaks[slot] = value;
    }
    store->next += total;
    sinty_gst_sample_unmap(sample, map);
}

double sinty_gst_waveform_peak(const void *data, int64_t from, int64_t to) {
    const waveform_store *store = data;
    float loudest = 0;
    if (from < 0)
        from = 0;
    if (to > store->count)
        to = store->count;
    for (int64_t i = from; i < to; i++)
        if (store->peaks[i] > loudest)
            loudest = store->peaks[i];
    return (double)loudest;
}
