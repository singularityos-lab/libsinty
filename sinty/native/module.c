#define _GNU_SOURCE
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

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

/* The toolkit libraries end with the digest of their interface. */
static int sinty_module_digested(const char *name) {
    const char *end = strstr(name, ".so.");
    return end != NULL && strlen(end + 4) == 64 && strspn(end + 4, "0123456789abcdef") == 64;
}

static const char *sinty_module_string(const char *data, size_t size, uint64_t offset) {
    return offset < size && memchr(data + offset, 0, size - offset) != NULL ? data + offset : NULL;
}

typedef struct {
    const char *name;
    int same;
    int other;
} sinty_module_search;

static int sinty_module_compare(struct dl_phdr_info *info, size_t size, void *data) {
    (void)size;
    sinty_module_search *search = data;
    const char *slash = strrchr(info->dlpi_name, '/');
    const char *loaded = slash != NULL ? slash + 1 : info->dlpi_name;
    const size_t stem = (size_t)(strstr(search->name, ".so.") - search->name) + 4;
    if (strncmp(loaded, search->name, stem) != 0 || !sinty_module_digested(loaded))
        return 0;
    if (strcmp(loaded, search->name) == 0)
        search->same = 1;
    else
        search->other = 1;
    return 0;
}

static const char sinty_module_runtime[] = "libfoundation-runtime.so.";

/* Another compiler gives the same runtime another digest. The names a module uses resolve to the one
   already loaded; the copy next to the module only has to be there for the loader. */
static void sinty_module_runtime_beside(const char *path, const char *name) {
    const char *slash = strrchr(path, '/');
    if (slash == NULL)
        return;
    char beside[4096];
    const int length = snprintf(beside, sizeof beside, "%.*s/%s", (int)(slash - path), path, name);
    if (length > 0 && (size_t)length < sizeof beside)
        dlopen(beside, RTLD_NOW | RTLD_LOCAL);
}

/* Copies the first toolkit library that a module needs and this process has loaded in another build. */
static int sinty_module_foreign(const char *path, const char *data, size_t size, char *found, size_t room) {
    ElfW(Ehdr) head;
    if (size < sizeof head)
        return 0;
    memcpy(&head, data, sizeof head);
    if (memcmp(head.e_ident, ELFMAG, SELFMAG) != 0 || head.e_shentsize != sizeof(ElfW(Shdr)) ||
        head.e_shoff > size || (size - head.e_shoff) / sizeof(ElfW(Shdr)) < head.e_shnum)
        return 0;
    for (size_t at = 0; at < head.e_shnum; at++) {
        ElfW(Shdr) part, names;
        memcpy(&part, data + head.e_shoff + at * sizeof part, sizeof part);
        if (part.sh_type != SHT_DYNAMIC || part.sh_link >= head.e_shnum)
            continue;
        memcpy(&names, data + head.e_shoff + part.sh_link * sizeof names, sizeof names);
        if (part.sh_offset > size || part.sh_size > size - part.sh_offset || names.sh_offset > size)
            return 0;
        for (size_t entry = 0; entry < part.sh_size / sizeof(ElfW(Dyn)); entry++) {
            ElfW(Dyn) item;
            memcpy(&item, data + part.sh_offset + entry * sizeof item, sizeof item);
            if (item.d_tag == DT_NULL)
                break;
            if (item.d_tag != DT_NEEDED)
                continue;
            const char *name = sinty_module_string(data + names.sh_offset, size - names.sh_offset, item.d_un.d_val);
            if (name == NULL || !sinty_module_digested(name))
                continue;
            sinty_module_search search = {name, 0, 0};
            dl_iterate_phdr(sinty_module_compare, &search);
            if (search.other && !search.same && strncmp(name, sinty_module_runtime, sizeof sinty_module_runtime - 1) == 0) {
                sinty_module_runtime_beside(path, name);
                continue;
            }
            if (search.other && !search.same) {
                snprintf(found, room, "it was built for another toolkit: %s", name);
                return 1;
            }
        }
    }
    return 0;
}

static int sinty_module_refused(const char *path, char *found, size_t room) {
    const int file = open(path, O_RDONLY | O_CLOEXEC);
    if (file < 0)
        return 0;
    struct stat about;
    int refused = 0;
    if (fstat(file, &about) == 0 && about.st_size > 0) {
        const size_t size = (size_t)about.st_size;
        void *data = mmap(NULL, size, PROT_READ, MAP_PRIVATE, file, 0);
        if (data != MAP_FAILED) {
            refused = sinty_module_foreign(path, data, size, found, room);
            munmap(data, size);
        }
    }
    close(file);
    return refused;
}

uint64_t sinty_module_open(const char *path, char **error) {
    if (error != NULL)
        *error = NULL;
    if (path == NULL) {
        if (error != NULL)
            *error = sinty_module_error("module path is null");
        return 0;
    }
    char found[320];
    if (sinty_module_refused(path, found, sizeof found)) {
        dlerror();
        if (error != NULL)
            *error = sinty_module_error(found);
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
