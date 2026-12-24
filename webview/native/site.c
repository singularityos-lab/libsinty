#define _GNU_SOURCE
#include "engine.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define OBJ(value) ((void *) (uintptr_t) (value))
#define NUM(value) ((uint64_t) (uintptr_t) (value))

typedef struct {
    void *type;
    const char *name;
    unsigned flags;
    size_t kind;
} property_spec;

enum { READABLE = 1, WRITABLE = 2, CONSTRUCT_ONLY = 8 };

static void copy_settings(void *from, void *to) {
    unsigned count = 0;
    property_spec **specs = web.g_object_class_list_properties(*(void **) from, &count);
    for (unsigned i = 0; i < count; i++) {
        unsigned flags = specs[i]->flags;
        if ((flags & READABLE) == 0 || (flags & WRITABLE) == 0) continue;
        if ((flags & (CONSTRUCT_ONLY | 0x80000000u)) != 0) continue;
        web_value value = {0};
        web.g_value_init(&value, specs[i]->kind);
        web.g_object_get_property(from, specs[i]->name, &value);
        web.g_object_set_property(to, specs[i]->name, &value);
        web.g_value_unset(&value);
    }
    web.g_free(specs);
}

/* Each line holds a kind (b, u or s), a name and a value, with tabs between them. */
static void change_setting(void *settings, char *line) {
    char *name = strchr(line, '\t');
    if (name == NULL) return;
    *name++ = 0;
    char *text = strchr(name, '\t');
    if (text == NULL) return;
    *text++ = 0;
    size_t kind = line[0] == 'b' ? 20 : line[0] == 'u' ? 28 : 64;
    property_spec *spec = web.g_object_class_find_property(*(void **) settings, name);
    if (spec == NULL || spec->kind != kind) return;
    web_value value = {0};
    web.g_value_init(&value, kind);
    if (kind == 20) web.g_value_set_boolean(&value, text[0] == '1');
    if (kind == 28) web.g_value_set_uint(&value, (unsigned) web.g_ascii_strtoull(text, NULL, 10));
    if (kind == 64) web.g_value_set_string(&value, text);
    web.g_object_set_property(settings, name, &value);
    web.g_value_unset(&value);
}

uint64_t sinty_web_settings_copy(uint64_t settings) {
    void *copy = web.webkit_settings_new();
    copy_settings(OBJ(settings), copy);
    return NUM(copy);
}

void sinty_web_page_settings(uint64_t page, uint64_t base, const char *agent, const char *changes) {
    void *settings = OBJ(sinty_web_settings_copy(base));
    if (agent != NULL) web.webkit_settings_set_user_agent(settings, agent);
    char **lines = web.g_strsplit(changes == NULL ? "" : changes, "\n", 0);
    for (int i = 0; lines[i] != NULL; i++) change_setting(settings, lines[i]);
    web.g_strfreev(lines);
    web.webkit_web_view_set_settings(((web_page *) OBJ(page))->view, settings);
    web.g_object_unref(settings);
}

const char *sinty_web_architecture(void) {
#if defined(__aarch64__)
    return "aarch64";
#else
    return "x86_64";
#endif
}

void sinty_web_policy_reload(uint64_t page, uint64_t decision) {
    void *action = web.webkit_navigation_policy_decision_get_navigation_action(OBJ(decision));
    void *request = web.g_object_ref(web.webkit_navigation_action_get_request(action));
    web.webkit_policy_decision_ignore(OBJ(decision));
    web.webkit_web_view_load_request(((web_page *) OBJ(page))->view, request);
    web.g_object_unref(request);
}

int32_t sinty_web_free_port(void) {
    int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, IPPROTO_TCP);
    if (fd < 0) return 0;
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t length = sizeof address;
    int32_t port = 0;
    if (bind(fd, (struct sockaddr *) &address, sizeof address) == 0 &&
        getsockname(fd, (struct sockaddr *) &address, &length) == 0) port = ntohs(address.sin_port);
    close(fd);
    return port;
}

int32_t sinty_web_is_arm64(void) {
#if defined(__aarch64__)
    return 1;
#else
    return 0;
#endif
}
