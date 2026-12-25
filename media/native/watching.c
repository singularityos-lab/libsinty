#define _GNU_SOURCE

#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct list_node {
    void *data;
    struct list_node *next;
    struct list_node *prev;
} list_node;

static uintptr_t core_symbol(const char *name)
{
    static void *library;
    void *open = __atomic_load_n(&library, __ATOMIC_ACQUIRE);
    if (open == NULL) {
        open = dlopen("libgstreamer-1.0.so.0", RTLD_NOW | RTLD_GLOBAL);
        __atomic_store_n(&library, open, __ATOMIC_RELEASE);
    }
    return open == NULL ? 0 : (uintptr_t)dlsym(open, name);
}

typedef struct {
    int holders;
    int done;
} pads_flag;

static void drop_flag(pads_flag *flag)
{
    if (__atomic_sub_fetch(&flag->holders, 1, __ATOMIC_ACQ_REL) == 0)
        free(flag);
}

static void flag_gone(void *data, void *closure)
{
    (void)closure;
    drop_flag(data);
}

static void pads_done(void *element, void *data)
{
    (void)element;
    __atomic_store_n(&((pads_flag *)data)->done, 1, __ATOMIC_RELEASE);
}

/* Remembers that an element opened its last pad. The element and the caller both hold the flag. */
void *sinty_gst_watch_pads(void *element)
{
    uint64_t (*connect)(void *, const char *, void (*)(void), void *, void (*)(void *, void *), int) =
        (uint64_t (*)(void *, const char *, void (*)(void), void *, void (*)(void *, void *), int))core_symbol("g_signal_connect_data");
    if (connect == NULL)
        return NULL;
    pads_flag *flag = calloc(1, sizeof(*flag));
    if (flag == NULL)
        return NULL;
    flag->holders = 2;
    connect(element, "no-more-pads", (void (*)(void))pads_done, flag, flag_gone, 0);
    return flag;
}

int sinty_gst_pads_done(void *flag)
{
    return __atomic_load_n(&((pads_flag *)flag)->done, __ATOMIC_ACQUIRE);
}

void sinty_gst_forget_pads(void *flag)
{
    if (flag != NULL)
        drop_flag(flag);
}

/* The names of the ranked video encoders that give a format, best first, one a line, to give back with free. */
char *sinty_gst_video_encoders(const char *format)
{
    list_node *(*elements)(uint64_t, int) = (list_node * (*)(uint64_t, int)) core_symbol("gst_element_factory_list_get_elements");
    list_node *(*filter)(list_node *, void *, int, int) = (list_node * (*)(list_node *, void *, int, int)) core_symbol("gst_element_factory_list_filter");
    void (*release)(list_node *) = (void (*)(list_node *))core_symbol("gst_plugin_feature_list_free");
    void *(*parse)(const char *) = (void *(*)(const char *))core_symbol("gst_caps_from_string");
    void (*drop_caps)(void *) = (void (*)(void *))core_symbol("gst_mini_object_unref");
    char *(*object_name)(void *) = (char *(*)(void *))core_symbol("gst_object_get_name");
    void (*drop_text)(void *) = (void (*)(void *))core_symbol("g_free");
    if (elements == NULL || filter == NULL || release == NULL || parse == NULL || drop_caps == NULL || object_name == NULL || drop_text == NULL)
        return NULL;
    void *caps = parse(format);
    if (caps == NULL)
        return NULL;
    const uint64_t video_encoder = (1ull << 1) | (1ull << 49);
    list_node *all = elements(video_encoder, 64);
    list_node *fitting = filter(all, caps, 1, 0);
    size_t used = 0;
    char *names = calloc(1, 1);
    for (list_node *node = fitting; node != NULL && names != NULL; node = node->next) {
        char *name = object_name(node->data);
        size_t length = strlen(name);
        char *grown = realloc(names, used + length + 2);
        if (grown == NULL) {
            drop_text(name);
            break;
        }
        names = grown;
        memcpy(names + used, name, length);
        used += length;
        names[used++] = '\n';
        names[used] = 0;
        drop_text(name);
    }
    release(fitting);
    release(all);
    drop_caps(caps);
    return names;
}

/* The factory an element came from, to give back with free. */
char *sinty_gst_factory_of(void *element)
{
    void *(*factory_of)(void *) = (void *(*)(void *))core_symbol("gst_element_get_factory");
    char *(*object_name)(void *) = (char *(*)(void *))core_symbol("gst_object_get_name");
    void (*drop_text)(void *) = (void (*)(void *))core_symbol("g_free");
    void *factory = factory_of == NULL ? NULL : factory_of(element);
    if (factory == NULL || object_name == NULL || drop_text == NULL)
        return NULL;
    char *name = object_name(factory);
    char *copy = name == NULL ? NULL : strdup(name);
    drop_text(name);
    return copy;
}

/* The next message of the wanted kinds within wait nanoseconds; the others are let go. 1 is the end, 2 an error. */
void *sinty_gst_bus_wanted(void *bus, uint64_t wait, int kinds)
{
    void *(*pop)(void *, uint64_t, int) = (void *(*)(void *, uint64_t, int))core_symbol("gst_bus_timed_pop_filtered");
    return pop == NULL ? NULL : pop(bus, wait, kinds);
}
