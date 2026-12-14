#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef void (*describe_fn)(const char *, const char *, const char *, const char *, void *);

static struct {
    int tried;
    void *lib;
    void *(*broker_init)(void);
    void (*broker_free)(void *);
    void *(*request_dict)(void *, const char *);
    void (*free_dict)(void *, void *);
    int (*dict_exists)(void *, const char *);
    void (*list_dicts)(void *, describe_fn, void *);
    int (*check)(void *, const char *, ssize_t);
    char **(*suggest)(void *, const char *, ssize_t, size_t *);
    void (*free_list)(void *, char **);
    void (*add)(void *, const char *, ssize_t);
} en;

static int load_enchant(void) {
    if (en.tried)
        return en.lib != NULL;
    en.tried = 1;
    en.lib = dlopen("libenchant-2.so.2", RTLD_LAZY | RTLD_LOCAL);
    if (en.lib == NULL)
        return 0;
#define SYM(field, name) *(void **)(&en.field) = dlsym(en.lib, name); if (en.field == NULL) { dlclose(en.lib); en.lib = NULL; return 0; }
    SYM(broker_init, "enchant_broker_init")
    SYM(broker_free, "enchant_broker_free")
    SYM(request_dict, "enchant_broker_request_dict")
    SYM(free_dict, "enchant_broker_free_dict")
    SYM(dict_exists, "enchant_broker_dict_exists")
    SYM(list_dicts, "enchant_broker_list_dicts")
    SYM(check, "enchant_dict_check")
    SYM(suggest, "enchant_dict_suggest")
    SYM(free_list, "enchant_dict_free_string_list")
    SYM(add, "enchant_dict_add")
#undef SYM
    return 1;
}

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
} joined_text;

static void joined_append(joined_text *joined, const char *item) {
    size_t size = strlen(item);
    size_t needed = joined->length + size + 2;
    if (needed > joined->capacity) {
        size_t capacity = joined->capacity == 0 ? 64 : joined->capacity;
        while (capacity < needed)
            capacity *= 2;
        char *data = realloc(joined->data, capacity);
        if (data == NULL)
            return;
        joined->data = data;
        joined->capacity = capacity;
    }
    if (joined->length > 0)
        joined->data[joined->length++] = '\n';
    memcpy(joined->data + joined->length, item, size);
    joined->length += size;
    joined->data[joined->length] = '\0';
}

static char *joined_finish(joined_text *joined) {
    if (joined->data == NULL)
        return calloc(1, 1);
    return joined->data;
}

int32_t sinty_spell_available(void) {
    return load_enchant();
}

void *sinty_spell_broker_new(void) {
    if (!load_enchant())
        return NULL;
    return en.broker_init();
}

void sinty_spell_broker_free(void *broker) {
    if (broker != NULL && load_enchant())
        en.broker_free(broker);
}

int32_t sinty_spell_dict_exists(void *broker, const char *tag) {
    if (broker == NULL || !load_enchant())
        return 0;
    return en.dict_exists(broker, tag) != 0;
}

void *sinty_spell_request_dict(void *broker, const char *tag) {
    if (broker == NULL || !load_enchant())
        return NULL;
    return en.request_dict(broker, tag);
}

void sinty_spell_free_dict(void *broker, void *dict) {
    if (broker != NULL && dict != NULL && load_enchant())
        en.free_dict(broker, dict);
}

static void describe_dict(const char *tag, const char *provider, const char *description, const char *file, void *data) {
    (void)provider;
    (void)description;
    (void)file;
    joined_append(data, tag);
}

char *sinty_spell_list_dicts(void *broker) {
    joined_text joined = {0};
    if (broker != NULL && load_enchant())
        en.list_dicts(broker, describe_dict, &joined);
    return joined_finish(&joined);
}

int32_t sinty_spell_check(void *dict, const char *word) {
    if (dict == NULL || !load_enchant())
        return 1;
    return en.check(dict, word, -1) == 0;
}

char *sinty_spell_suggest(void *dict, const char *word) {
    joined_text joined = {0};
    if (dict != NULL && load_enchant()) {
        size_t count = 0;
        char **list = en.suggest(dict, word, -1, &count);
        if (list != NULL) {
            for (size_t i = 0; i < count; i++)
                if (list[i] != NULL)
                    joined_append(&joined, list[i]);
            en.free_list(dict, list);
        }
    }
    return joined_finish(&joined);
}

void sinty_spell_add(void *dict, const char *word) {
    if (dict != NULL && load_enchant())
        en.add(dict, word, -1);
}

void sinty_spell_free_text(char *text) {
    free(text);
}
