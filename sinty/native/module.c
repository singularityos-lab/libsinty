#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static char *sinty_module_error(const char *fallback) {
    const char *text = dlerror();
    if (text == NULL)
        text = fallback;
    const size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (copy == NULL)
        return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}

uint64_t sinty_module_open(const char *path, char **error) {
    if (error != NULL)
        *error = NULL;
    if (path == NULL) {
        if (error != NULL)
            *error = sinty_module_error("module path is null");
        return 0;
    }
    dlerror();
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == NULL) {
        if (error != NULL)
            *error = sinty_module_error("dlopen failed");
        return 0;
    }
    return (uint64_t)(uintptr_t)handle;
}

uint64_t sinty_module_symbol(uint64_t handle, const char *name, char **error) {
    if (error != NULL)
        *error = NULL;
    if (handle == 0 || name == NULL) {
        char *message = sinty_module_error("module symbol request is null");
        if (error != NULL)
            *error = message;
        else
            free(message);
        return 0;
    }
    dlerror();
    void *symbol = dlsym((void *)(uintptr_t)handle, name);
    if (symbol == NULL) {
        if (error != NULL)
            *error = sinty_module_error("dlsym failed");
        return 0;
    }
    return (uint64_t)(uintptr_t)symbol;
}

int32_t sinty_module_close(uint64_t handle, char **error) {
    if (error != NULL)
        *error = NULL;
    if (handle == 0)
        return 0;
    dlerror();
    if (dlclose((void *)(uintptr_t)handle) != 0) {
        if (error != NULL)
            *error = sinty_module_error("dlclose failed");
        return -1;
    }
    return 0;
}

typedef struct {
    const char *data;
    size_t length;
    uint8_t owned;
} sinty_module_text;

sinty_module_text sinty_module_make(uint64_t entry) {
    return ((sinty_module_text (*)(void))(uintptr_t)entry)();
}

sinty_module_text sinty_module_answer(uint64_t entry, const char *first, const char *second, const char *third) {
    return ((sinty_module_text (*)(const char *, const char *, const char *))(uintptr_t)entry)(first, second, third);
}
