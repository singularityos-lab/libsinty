#define _GNU_SOURCE

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct list_node {
    void *data;
    struct list_node *next;
    struct list_node *prev;
} list_node;

static uintptr_t core_symbol(const char *name) {
    static void *library;
    void *open = __atomic_load_n(&library, __ATOMIC_ACQUIRE);
    if (open == NULL) {
        open = dlopen("libgstreamer-1.0.so.0", RTLD_NOW | RTLD_GLOBAL);
        __atomic_store_n(&library, open, __ATOMIC_RELEASE);
    }
    return open == NULL ? 0 : (uintptr_t)dlsym(open, name);
}

/* The elements directly inside a bin, each with a reference; -1 when the element is no bin. */
int sinty_gst_bin_children(void *bin, void **out, int capacity) {
    size_t (*bin_type)(void) = (size_t (*)(void))core_symbol("gst_bin_get_type");
    int (*is_a)(void *, size_t) = (int (*)(void *, size_t))core_symbol("g_type_check_instance_is_a");
    void *(*iterate)(void *) = (void *(*)(void *))core_symbol("gst_bin_iterate_elements");
    int (*next)(void *, void *) = (int (*)(void *, void *))core_symbol("gst_iterator_next");
    void (*release)(void *) = (void (*)(void *))core_symbol("gst_iterator_free");
    void *(*get_object)(const void *) = (void *(*)(const void *))core_symbol("g_value_get_object");
    void (*unset)(void *) = (void (*)(void *))core_symbol("g_value_unset");
    void *(*ref)(void *) = (void *(*)(void *))core_symbol("gst_object_ref");
    if (bin == NULL || bin_type == NULL || is_a == NULL || iterate == NULL || next == NULL || release == NULL || get_object == NULL || unset == NULL || ref == NULL)
        return -1;
    if (!is_a(bin, bin_type()))
        return -1;
    void *items = iterate(bin);
    uint64_t value[3] = {0, 0, 0};
    int count = 0;
    while (count < capacity && next(items, value) == 1) {
        out[count++] = ref(get_object(value));
        unset(value);
    }
    release(items);
    return count;
}

/* The formats a capture device offers, as text to give back with free. */
char *sinty_gst_device_caps(void *device) {
    void *(*get)(void *) = (void *(*)(void *))core_symbol("gst_device_get_caps");
    char *(*describe)(const void *) = (char *(*)(const void *))core_symbol("gst_caps_to_string");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_mini_object_unref");
    void (*release)(void *) = (void (*)(void *))core_symbol("g_free");
    if (get == NULL || describe == NULL || unref == NULL || release == NULL)
        return NULL;
    void *caps = get(device);
    if (caps == NULL)
        return NULL;
    char *words = describe(caps);
    char *copy = words == NULL ? NULL : strdup(words);
    release(words);
    unref(caps);
    return copy;
}

typedef struct {
    char factory[64];
    char property[64];
    char *value;
} inner_setting;

static void free_inner(void *data, void *closure) {
    (void)closure;
    inner_setting *setting = data;
    free(setting->value);
    free(setting);
}

static void set_inner(void *bin, void *inside, void *element, void *data) {
    (void)bin;
    (void)inside;
    inner_setting *setting = data;
    void *(*factory_of)(void *) = (void *(*)(void *))core_symbol("gst_element_get_factory");
    char *(*object_name)(void *) = (char *(*)(void *))core_symbol("gst_object_get_name");
    void (*release)(void *) = (void (*)(void *))core_symbol("g_free");
    void (*set)(void *, const char *, const char *) = (void (*)(void *, const char *, const char *))core_symbol("gst_util_set_object_arg");
    void *factory = factory_of == NULL ? NULL : factory_of(element);
    if (factory == NULL || object_name == NULL || release == NULL || set == NULL)
        return;
    char *name = object_name(factory);
    if (name != NULL && strcmp(name, setting->factory) == 0)
        set(element, setting->property, setting->value);
    release(name);
}

/* Sets a property on every element of one factory that a bin adds at any depth from now on. */
int sinty_gst_set_inner(void *bin, const char *factory, const char *property, const char *value) {
    uint64_t (*connect)(void *, const char *, void (*)(void), void *, void (*)(void *, void *), int) =
        (uint64_t (*)(void *, const char *, void (*)(void), void *, void (*)(void *, void *), int))core_symbol("g_signal_connect_data");
    if (connect == NULL || strlen(factory) > 63 || strlen(property) > 63)
        return 0;
    inner_setting *setting = calloc(1, sizeof(*setting));
    if (setting == NULL)
        return 0;
    strcpy(setting->factory, factory);
    strcpy(setting->property, property);
    setting->value = strdup(value);
    return connect(bin, "deep-element-added", (void (*)(void))set_inner, setting, free_inner, 0) != 0;
}

/* Whether a fixed pad of an element is linked. */
int sinty_gst_pad_linked(void *element, const char *pad) {
    void *(*static_pad)(void *, const char *) = (void *(*)(void *, const char *))core_symbol("gst_element_get_static_pad");
    int (*linked)(void *) = (int (*)(void *))core_symbol("gst_pad_is_linked");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_object_unref");
    void *found = static_pad == NULL ? NULL : static_pad(element, pad);
    if (found == NULL || linked == NULL)
        return 0;
    int result = linked(found);
    unref(found);
    return result;
}

typedef struct {
    const char *name;
    int direction;
    int presence;
    void *caps;
} static_template_head;

/* Whether both factories exist and the second takes some format of every output of the first. */
int sinty_gst_factory_feeds(const char *source, const char *sink) {
    void *(*find)(const char *) = (void *(*)(const char *))core_symbol("gst_element_factory_find");
    const list_node *(*templates)(void *) = (const list_node *(*)(void *))core_symbol("gst_element_factory_get_static_pad_templates");
    void *(*caps_of)(void *) = (void *(*)(void *))core_symbol("gst_static_pad_template_get_caps");
    int (*can_sink)(void *, const void *) = (int (*)(void *, const void *))core_symbol("gst_element_factory_can_sink_any_caps");
    void (*drop_caps)(void *) = (void (*)(void *))core_symbol("gst_mini_object_unref");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_object_unref");
    if (find == NULL || templates == NULL || caps_of == NULL || can_sink == NULL || drop_caps == NULL || unref == NULL)
        return 0;
    void *from = find(source);
    void *to = find(sink);
    int fits = from != NULL && to != NULL;
    for (const list_node *node = fits ? templates(from) : NULL; node != NULL && fits; node = node->next) {
        static_template_head *head = node->data;
        if (head->direction != 1)
            continue;
        void *caps = caps_of(node->data);
        if (!can_sink(to, caps))
            fits = 0;
        drop_caps(caps);
    }
    if (from != NULL)
        unref(from);
    if (to != NULL)
        unref(to);
    return fits;
}

/* An empty list of chapters for a muxer that takes one, else NULL. */
void *sinty_gst_new_chapters(void *muxer) {
    size_t (*setter_type)(void) = (size_t (*)(void))core_symbol("gst_toc_setter_get_type");
    int (*is_a)(void *, size_t) = (int (*)(void *, size_t))core_symbol("g_type_check_instance_is_a");
    void *(*new_entry)(int, const char *) = (void *(*)(int, const char *))core_symbol("gst_toc_entry_new");
    if (setter_type == NULL || is_a == NULL || new_entry == NULL || !is_a(muxer, setter_type()))
        return NULL;
    return new_entry(-1, "edition");
}

void sinty_gst_add_chapter(void *edition, int number, int64_t start, int64_t stop, const char *title) {
    void *(*new_entry)(int, const char *) = (void *(*)(int, const char *))core_symbol("gst_toc_entry_new");
    void (*set_times)(void *, int64_t, int64_t) = (void (*)(void *, int64_t, int64_t))core_symbol("gst_toc_entry_set_start_stop_times");
    void *(*new_tags)(void) = (void *(*)(void))core_symbol("gst_tag_list_new_empty");
    void (*add_tag)(void *, int, const char *, ...) = (void (*)(void *, int, const char *, ...))core_symbol("gst_tag_list_add");
    void (*set_tags)(void *, void *) = (void (*)(void *, void *))core_symbol("gst_toc_entry_set_tags");
    void (*add_child)(void *, void *) = (void (*)(void *, void *))core_symbol("gst_toc_entry_append_sub_entry");
    char name[32];
    snprintf(name, sizeof(name), "chapter%d", number);
    void *chapter = new_entry(3, name);
    set_times(chapter, start, stop);
    void *tags = new_tags();
    add_tag(tags, 3, "title", title, NULL);
    set_tags(chapter, tags);
    add_child(edition, chapter);
}

/* Gives the list to the muxer; the list is used up. */
void sinty_gst_use_chapters(void *muxer, void *edition) {
    void *(*new_toc)(int) = (void *(*)(int))core_symbol("gst_toc_new");
    void (*add_entry)(void *, void *) = (void (*)(void *, void *))core_symbol("gst_toc_append_entry");
    void (*set_toc)(void *, void *) = (void (*)(void *, void *))core_symbol("gst_toc_setter_set_toc");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_mini_object_unref");
    void *toc = new_toc(1);
    add_entry(toc, edition);
    set_toc(muxer, toc);
    unref(toc);
}

/* Whether an element takes tags from the program. */
int sinty_gst_takes_tags(void *element) {
    size_t (*setter_type)(void) = (size_t (*)(void))core_symbol("gst_tag_setter_get_type");
    int (*is_a)(void *, size_t) = (int (*)(void *, size_t))core_symbol("g_type_check_instance_is_a");
    return setter_type != NULL && is_a != NULL && is_a(element, setter_type());
}

/* The installed elements as lines of name, title and class between tabs, to give back with free. */
char *sinty_gst_factories(void) {
    void *(*registry)(void) = (void *(*)(void))core_symbol("gst_registry_get");
    size_t (*factory_type)(void) = (size_t (*)(void))core_symbol("gst_element_factory_get_type");
    list_node *(*features)(void *, size_t) = (list_node *(*)(void *, size_t))core_symbol("gst_registry_get_feature_list");
    void (*release)(list_node *) = (void (*)(list_node *))core_symbol("gst_plugin_feature_list_free");
    const char *(*metadata)(void *, const char *) = (const char *(*)(void *, const char *))core_symbol("gst_element_factory_get_metadata");
    char *(*object_name)(void *) = (char *(*)(void *))core_symbol("gst_object_get_name");
    void (*give_back)(void *) = (void (*)(void *))core_symbol("g_free");
    if (registry == NULL || factory_type == NULL || features == NULL || release == NULL || metadata == NULL || object_name == NULL || give_back == NULL)
        return NULL;
    char *text = NULL;
    size_t size = 0;
    FILE *out = open_memstream(&text, &size);
    if (out == NULL)
        return NULL;
    list_node *list = features(registry(), factory_type());
    for (list_node *node = list; node != NULL; node = node->next) {
        char *name = object_name(node->data);
        const char *title = metadata(node->data, "long-name");
        const char *class = metadata(node->data, "klass");
        fprintf(out, "%s\t%s\t%s\n", name == NULL ? "" : name, title == NULL ? "" : title, class == NULL ? "" : class);
        give_back(name);
    }
    release(list);
    fclose(out);
    return text;
}

/* Whether a sink of an element takes some format. */
int sinty_gst_factory_takes(const char *factory, const char *format) {
    void *(*find)(const char *) = (void *(*)(const char *))core_symbol("gst_element_factory_find");
    void *(*parse)(const char *) = (void *(*)(const char *))core_symbol("gst_caps_from_string");
    int (*can_sink)(void *, const void *) = (int (*)(void *, const void *))core_symbol("gst_element_factory_can_sink_any_caps");
    void (*drop_caps)(void *) = (void (*)(void *))core_symbol("gst_mini_object_unref");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_object_unref");
    if (find == NULL || parse == NULL || can_sink == NULL || drop_caps == NULL || unref == NULL)
        return 0;
    void *found = find(factory);
    void *caps = parse(format);
    int takes = found != NULL && caps != NULL && can_sink(found, caps);
    if (caps != NULL)
        drop_caps(caps);
    if (found != NULL)
        unref(found);
    return takes;
}

/* How eagerly an element is picked, -1 when it is not installed. */
int sinty_gst_rank_of(const char *factory) {
    void *(*find)(const char *) = (void *(*)(const char *))core_symbol("gst_element_factory_find");
    unsigned (*rank)(void *) = (unsigned (*)(void *))core_symbol("gst_plugin_feature_get_rank");
    void (*unref)(void *) = (void (*)(void *))core_symbol("gst_object_unref");
    if (find == NULL || rank == NULL || unref == NULL)
        return -1;
    void *found = find(factory);
    if (found == NULL)
        return -1;
    int result = (int)rank(found);
    unref(found);
    return result;
}

typedef struct {
    void *type;
    const char *name;
    unsigned flags;
    size_t value_type;
} param_head;

/* Whether a property holds an int or an unsigned int: the fundamental types 6 and 7. */
int sinty_gst_whole_property(void *element, const char *name) {
    param_head *(*find)(void *, const char *) = (param_head *(*)(void *, const char *))core_symbol("g_object_class_find_property");
    if (find == NULL || element == NULL)
        return 0;
    param_head *found = find(*(void **)element, name);
    return found != NULL && (found->value_type == 6 << 2 || found->value_type == 7 << 2);
}
