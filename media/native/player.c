#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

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
} mini_object_abi;

typedef struct {
    mini_object_abi mini_object;
    unsigned type;
} message_abi;

typedef struct {
    uint32_t domain;
    int code;
    char *message;
} error_abi;

typedef struct {
    int fd;
    unsigned short events;
    unsigned short revents;
} poll_fd_abi;

static struct {
    int tried;
    int ready;
    void *core;
    void *app;
    int (*init_check)(int *, char ***, error_abi **);
    void *(*factory_make)(const char *, const char *);
    void (*object_set)(void *, const char *, ...);
    void (*object_get)(void *, const char *, ...);
    void *(*object_ref)(void *);
    void (*object_unref)(void *);
    void *(*object_ref_sink)(void *);
    void (*mini_object_unref)(void *);
    int (*set_state)(void *, int);
    int (*seek_simple)(void *, int, int, int64_t);
    int (*query_position)(void *, int, int64_t *);
    int (*query_duration)(void *, int, int64_t *);
    void *(*get_bus)(void *);
    void (*bus_get_pollfd)(void *, poll_fd_abi *);
    void *(*bus_pop)(void *);
    const char *(*message_type_get_name)(unsigned);
    void (*parse_error)(void *, error_abi **, char **);
    void (*parse_tag)(void *, void **);
    int (*tag_list_get_string)(void *, const char *, char **);
    int (*tag_list_get_sample)(void *, const char *, void **);
    void *(*sample_get_buffer)(void *);
    void *(*sample_get_caps)(void *);
    size_t (*buffer_get_size)(void *);
    size_t (*buffer_extract)(void *, size_t, void *, size_t);
    void *(*caps_from_string)(const char *);
    void *(*caps_get_structure)(void *, unsigned);
    int (*structure_get_int)(void *, const char *, int *);
    void *(*bin_new)(const char *);
    int (*bin_add)(void *, void *);
    int (*element_link)(void *, void *);
    void *(*get_static_pad)(void *, const char *);
    void *(*ghost_pad_new)(const char *, void *);
    int (*add_pad)(void *, void *);
    void (*error_free)(error_abi *);
    void (*free)(void *);
    void (*app_sink_set_caps)(void *, void *);
    void (*app_sink_set_max_buffers)(void *, unsigned);
    void (*app_sink_set_drop)(void *, int);
    void *(*app_sink_try_pull_sample)(void *, uint64_t);
    void *(*app_sink_try_pull_preroll)(void *, uint64_t);
} gst;

typedef struct {
    void *bin;
    void *sink;
    int64_t shown;
} sinty_media_video;

typedef struct {
    void *playbin;
    void *bus;
    char *error;
    char *title;
    char *artist;
    char *album;
    uint8_t *cover;
    size_t cover_size;
    int cover_ready;
} sinty_media_player;

enum {
    MESSAGE_NONE = 0,
    MESSAGE_READY = 1,
    MESSAGE_DURATION = 2,
    MESSAGE_END = 3,
    MESSAGE_ERROR = 4,
    MESSAGE_TAGS = 5,
    MESSAGE_OTHER = 6
};

enum {
    FORMAT_TIME = 3,
    SEEK_FLUSH = 1,
    SEEK_ACCURATE = 2,
    SEEK_KEY_UNIT = 4,
    SEEK_SNAP_NEAREST = 96
};

static int load_symbol(void *library, const char *name, void *slot) {
    void *symbol = dlsym(library, name);
    memcpy(slot, &symbol, sizeof(symbol));
    return symbol != NULL;
}

static int load_gstreamer(void) {
    if (gst.tried)
        return gst.ready;
    gst.tried = 1;
    gst.core = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (gst.core == NULL)
        return 0;
    gst.app = dlopen("libgstapp-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    if (gst.app == NULL)
        return 0;
    int found = 1;
    found &= load_symbol(gst.core, "gst_init_check", &gst.init_check);
    found &= load_symbol(gst.core, "gst_element_factory_make", &gst.factory_make);
    found &= load_symbol(gst.core, "g_object_set", &gst.object_set);
    found &= load_symbol(gst.core, "g_object_get", &gst.object_get);
    found &= load_symbol(gst.core, "gst_object_ref", &gst.object_ref);
    found &= load_symbol(gst.core, "gst_object_unref", &gst.object_unref);
    found &= load_symbol(gst.core, "gst_object_ref_sink", &gst.object_ref_sink);
    found &= load_symbol(gst.core, "gst_mini_object_unref", &gst.mini_object_unref);
    found &= load_symbol(gst.core, "gst_element_set_state", &gst.set_state);
    found &= load_symbol(gst.core, "gst_element_seek_simple", &gst.seek_simple);
    found &= load_symbol(gst.core, "gst_element_query_position", &gst.query_position);
    found &= load_symbol(gst.core, "gst_element_query_duration", &gst.query_duration);
    found &= load_symbol(gst.core, "gst_element_get_bus", &gst.get_bus);
    found &= load_symbol(gst.core, "gst_bus_get_pollfd", &gst.bus_get_pollfd);
    found &= load_symbol(gst.core, "gst_bus_pop", &gst.bus_pop);
    found &= load_symbol(gst.core, "gst_message_type_get_name", &gst.message_type_get_name);
    found &= load_symbol(gst.core, "gst_message_parse_error", &gst.parse_error);
    found &= load_symbol(gst.core, "gst_message_parse_tag", &gst.parse_tag);
    found &= load_symbol(gst.core, "gst_tag_list_get_string", &gst.tag_list_get_string);
    found &= load_symbol(gst.core, "gst_tag_list_get_sample", &gst.tag_list_get_sample);
    found &= load_symbol(gst.core, "gst_sample_get_buffer", &gst.sample_get_buffer);
    found &= load_symbol(gst.core, "gst_sample_get_caps", &gst.sample_get_caps);
    found &= load_symbol(gst.core, "gst_buffer_get_size", &gst.buffer_get_size);
    found &= load_symbol(gst.core, "gst_buffer_extract", &gst.buffer_extract);
    found &= load_symbol(gst.core, "gst_caps_from_string", &gst.caps_from_string);
    found &= load_symbol(gst.core, "gst_caps_get_structure", &gst.caps_get_structure);
    found &= load_symbol(gst.core, "gst_structure_get_int", &gst.structure_get_int);
    found &= load_symbol(gst.core, "gst_bin_new", &gst.bin_new);
    found &= load_symbol(gst.core, "gst_bin_add", &gst.bin_add);
    found &= load_symbol(gst.core, "gst_element_link", &gst.element_link);
    found &= load_symbol(gst.core, "gst_element_get_static_pad", &gst.get_static_pad);
    found &= load_symbol(gst.core, "gst_ghost_pad_new", &gst.ghost_pad_new);
    found &= load_symbol(gst.core, "gst_element_add_pad", &gst.add_pad);
    found &= load_symbol(gst.core, "g_error_free", &gst.error_free);
    found &= load_symbol(gst.core, "g_free", &gst.free);
    found &= load_symbol(gst.app, "gst_app_sink_set_caps", &gst.app_sink_set_caps);
    found &= load_symbol(gst.app, "gst_app_sink_set_max_buffers", &gst.app_sink_set_max_buffers);
    found &= load_symbol(gst.app, "gst_app_sink_set_drop", &gst.app_sink_set_drop);
    found &= load_symbol(gst.app, "gst_app_sink_try_pull_sample", &gst.app_sink_try_pull_sample);
    found &= load_symbol(gst.app, "gst_app_sink_try_pull_preroll", &gst.app_sink_try_pull_preroll);
    if (!found)
        return 0;
    error_abi *problem = NULL;
    if (!gst.init_check(NULL, NULL, &problem)) {
        if (problem != NULL)
            gst.error_free(problem);
        return 0;
    }
    gst.ready = 1;
    return 1;
}

static char *copy_text(const char *value) {
    size_t size = strlen(value) + 1;
    char *copy = malloc(size);
    if (copy != NULL)
        memcpy(copy, value, size);
    return copy;
}

static void replace_text(char **slot, const char *value) {
    free(*slot);
    *slot = value == NULL ? NULL : copy_text(value);
}

int sinty_media_available(void) {
    return load_gstreamer();
}

sinty_media_video *sinty_media_video_new(void) {
    if (!load_gstreamer())
        return NULL;
    void *convert = gst.factory_make("videoconvert", NULL);
    if (convert == NULL)
        return NULL;
    void *sink = gst.factory_make("appsink", NULL);
    if (sink == NULL) {
        gst.object_unref(gst.object_ref_sink(convert));
        return NULL;
    }
    sinty_media_video *video = calloc(1, sizeof(*video));
    if (video == NULL) {
        gst.object_unref(gst.object_ref_sink(convert));
        gst.object_unref(gst.object_ref_sink(sink));
        return NULL;
    }
    void *caps = gst.caps_from_string("video/x-raw,format=RGBA");
    if (caps != NULL) {
        gst.app_sink_set_caps(sink, caps);
        gst.mini_object_unref(caps);
    }
    gst.app_sink_set_max_buffers(sink, 2);
    gst.app_sink_set_drop(sink, 1);
    void *bin = gst.bin_new(NULL);
    gst.bin_add(bin, convert);
    gst.bin_add(bin, sink);
    gst.element_link(convert, sink);
    void *pad = gst.get_static_pad(convert, "sink");
    if (pad != NULL) {
        void *ghost = gst.ghost_pad_new("sink", pad);
        gst.add_pad(bin, ghost);
        gst.object_unref(pad);
    }
    video->bin = gst.object_ref_sink(bin);
    video->sink = gst.object_ref(sink);
    return video;
}

void sinty_media_video_free(sinty_media_video *video) {
    if (video == NULL)
        return;
    gst.object_unref(video->sink);
    gst.object_unref(video->bin);
    free(video);
}

int64_t sinty_media_video_shown(const sinty_media_video *video) {
    return video == NULL ? 0 : video->shown;
}

void sinty_media_video_count(sinty_media_video *video, int64_t shown) {
    if (video != NULL)
        video->shown = shown;
}

static void *pull_frame_sample(sinty_media_video *video, int preroll) {
    if (preroll)
        return gst.app_sink_try_pull_preroll(video->sink, 0);
    void *latest = NULL;
    for (;;) {
        void *found = gst.app_sink_try_pull_sample(video->sink, 0);
        if (found == NULL)
            break;
        if (latest != NULL)
            gst.mini_object_unref(latest);
        latest = found;
    }
    return latest;
}

uint8_t *sinty_media_video_pull(sinty_media_video *video, int preroll, int32_t *width, int32_t *height, size_t *size) {
    if (video == NULL)
        return NULL;
    void *sample = pull_frame_sample(video, preroll);
    if (sample == NULL)
        return NULL;
    uint8_t *pixels = NULL;
    void *caps = gst.sample_get_caps(sample);
    void *buffer = gst.sample_get_buffer(sample);
    int found_width = 0;
    int found_height = 0;
    void *structure = caps == NULL ? NULL : gst.caps_get_structure(caps, 0);
    int sized = structure != NULL
        && gst.structure_get_int(structure, "width", &found_width)
        && gst.structure_get_int(structure, "height", &found_height)
        && found_width > 0 && found_height > 0;
    if (sized && buffer != NULL) {
        size_t length = gst.buffer_get_size(buffer);
        pixels = length == 0 ? NULL : malloc(length);
        if (pixels != NULL) {
            *size = gst.buffer_extract(buffer, 0, pixels, length);
            *width = found_width;
            *height = found_height;
        }
    }
    gst.mini_object_unref(sample);
    return pixels;
}

sinty_media_player *sinty_media_player_new(sinty_media_video *video) {
    if (!load_gstreamer())
        return NULL;
    void *playbin = gst.factory_make("playbin", NULL);
    if (playbin == NULL)
        return NULL;
    sinty_media_player *player = calloc(1, sizeof(*player));
    if (player == NULL) {
        gst.object_unref(gst.object_ref_sink(playbin));
        return NULL;
    }
    player->playbin = gst.object_ref_sink(playbin);
    if (video != NULL)
        gst.object_set(player->playbin, "video-sink", video->bin, NULL);
    player->bus = gst.get_bus(player->playbin);
    return player;
}

void sinty_media_player_free(sinty_media_player *player) {
    if (player == NULL)
        return;
    gst.set_state(player->playbin, 1);
    if (player->bus != NULL)
        gst.object_unref(player->bus);
    gst.object_unref(player->playbin);
    free(player->error);
    free(player->title);
    free(player->artist);
    free(player->album);
    free(player->cover);
    free(player);
}

int sinty_media_player_bus_fd(sinty_media_player *player) {
    if (player == NULL || player->bus == NULL)
        return -1;
    poll_fd_abi descriptor = { -1, 0, 0 };
    gst.bus_get_pollfd(player->bus, &descriptor);
    return descriptor.fd;
}

void sinty_media_player_set_uri(sinty_media_player *player, const char *uri) {
    gst.object_set(player->playbin, "uri", uri, NULL);
}

void sinty_media_player_set_mute(sinty_media_player *player, int muted) {
    gst.object_set(player->playbin, "mute", muted ? 1 : 0, NULL);
}

void sinty_media_player_set_volume(sinty_media_player *player, double volume) {
    gst.object_set(player->playbin, "volume", volume, NULL);
}

int sinty_media_player_set_state(sinty_media_player *player, int state) {
    return gst.set_state(player->playbin, state);
}

int sinty_media_player_seek(sinty_media_player *player, int64_t target, int accurate) {
    int flags = SEEK_FLUSH;
    if (accurate)
        flags |= SEEK_ACCURATE;
    else
        flags |= SEEK_KEY_UNIT | SEEK_SNAP_NEAREST;
    return gst.seek_simple(player->playbin, FORMAT_TIME, flags, target);
}

int sinty_media_player_position(sinty_media_player *player, int64_t *position) {
    return gst.query_position(player->playbin, FORMAT_TIME, position);
}

int sinty_media_player_duration(sinty_media_player *player, int64_t *duration) {
    return gst.query_duration(player->playbin, FORMAT_TIME, duration);
}

int32_t sinty_media_player_video_tracks(sinty_media_player *player) {
    int tracks = 0;
    gst.object_get(player->playbin, "n-video", &tracks, NULL);
    return tracks;
}

static void keep_tag(char **slot, void *tags, const char *tag) {
    if (*slot != NULL && **slot != '\0')
        return;
    char *found = NULL;
    if (!gst.tag_list_get_string(tags, tag, &found) || found == NULL)
        return;
    replace_text(slot, found);
    gst.free(found);
}

static int take_cover(sinty_media_player *player, void *tags, const char *tag) {
    void *sample = NULL;
    if (!gst.tag_list_get_sample(tags, tag, &sample) || sample == NULL)
        return 0;
    int taken = 0;
    void *buffer = gst.sample_get_buffer(sample);
    size_t length = buffer == NULL ? 0 : gst.buffer_get_size(buffer);
    uint8_t *data = length == 0 ? NULL : malloc(length);
    if (data != NULL) {
        free(player->cover);
        player->cover = data;
        player->cover_size = gst.buffer_extract(buffer, 0, data, length);
        player->cover_ready = 1;
        taken = 1;
    }
    gst.mini_object_unref(sample);
    return taken;
}

static void read_tags(sinty_media_player *player, void *message) {
    void *tags = NULL;
    gst.parse_tag(message, &tags);
    if (tags == NULL)
        return;
    keep_tag(&player->title, tags, "title");
    keep_tag(&player->artist, tags, "artist");
    keep_tag(&player->album, tags, "album");
    if (!take_cover(player, tags, "image"))
        take_cover(player, tags, "preview-image");
    gst.mini_object_unref(tags);
}

static void read_error(sinty_media_player *player, void *message) {
    error_abi *problem = NULL;
    char *debug = NULL;
    gst.parse_error(message, &problem, &debug);
    replace_text(&player->error, problem != NULL && problem->message != NULL ? problem->message : "");
    if (problem != NULL)
        gst.error_free(problem);
    if (debug != NULL)
        gst.free(debug);
}

int sinty_media_player_next_message(sinty_media_player *player) {
    if (player == NULL || player->bus == NULL)
        return MESSAGE_NONE;
    void *message = gst.bus_pop(player->bus);
    if (message == NULL)
        return MESSAGE_NONE;
    const message_abi *header = message;
    const char *name = gst.message_type_get_name(header->type);
    int kind = MESSAGE_OTHER;
    if (name != NULL && strcmp(name, "async-done") == 0)
        kind = MESSAGE_READY;
    if (name != NULL && strcmp(name, "duration-changed") == 0)
        kind = MESSAGE_DURATION;
    if (name != NULL && strcmp(name, "eos") == 0)
        kind = MESSAGE_END;
    if (name != NULL && strcmp(name, "error") == 0) {
        read_error(player, message);
        kind = MESSAGE_ERROR;
    }
    if (name != NULL && strcmp(name, "tag") == 0) {
        read_tags(player, message);
        kind = MESSAGE_TAGS;
    }
    gst.mini_object_unref(message);
    return kind;
}

const char *sinty_media_player_text(const sinty_media_player *player, int which) {
    const char *value = NULL;
    if (which == 0)
        value = player->title;
    if (which == 1)
        value = player->artist;
    if (which == 2)
        value = player->album;
    if (which == 3)
        value = player->error;
    return value == NULL ? "" : value;
}

void sinty_media_player_clear_tags(sinty_media_player *player) {
    replace_text(&player->title, NULL);
    replace_text(&player->artist, NULL);
    replace_text(&player->album, NULL);
    free(player->cover);
    player->cover = NULL;
    player->cover_size = 0;
    player->cover_ready = 0;
}

const uint8_t *sinty_media_player_cover(sinty_media_player *player, size_t *size) {
    if (!player->cover_ready)
        return NULL;
    player->cover_ready = 0;
    *size = player->cover_size;
    return player->cover;
}

void sinty_media_free(void *memory) {
    free(memory);
}
