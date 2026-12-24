#define _GNU_SOURCE
#include "engine.h"

#include <stdlib.h>
#include <string.h>

#define OBJ(value) ((void *) (uintptr_t) (value))
#define NUM(value) ((uint64_t) (uintptr_t) (value))
#define PAGE(value) ((web_page *) (uintptr_t) (value))

static char **split(const char *lines) {
    return lines != NULL && lines[0] != 0 ? web.g_strsplit(lines, "\n", -1) : NULL;
}

static char *join(char **parts) {
    void *text = web.g_string_new(NULL);
    for (int i = 0; parts != NULL && parts[i] != NULL; i++) {
        if (i > 0) web.g_string_append_len(text, "\n", 1);
        web.g_string_append_len(text, parts[i], -1);
    }
    return web.g_string_free(text, 0);
}

void sinty_web_set_flag(uint64_t object, const char *name, int32_t value) {
    web.g_object_set(OBJ(object), name, value, NULL);
}

void sinty_web_set_text(uint64_t object, const char *name, const char *value) {
    web.g_object_set(OBJ(object), name, value, NULL);
}

int32_t sinty_web_get_flag(uint64_t object, const char *name) {
    int value = 0;
    web.g_object_get(OBJ(object), name, &value, NULL);
    return value;
}

char *sinty_web_get_text(uint64_t object, const char *name) {
    char *value = NULL;
    web.g_object_get(OBJ(object), name, &value, NULL);
    return value;
}

uint64_t sinty_web_settings_new(void) {
    if (web_display() == NULL) return 0;
    return NUM(web.webkit_settings_new());
}

void sinty_web_settings_agent(uint64_t settings, const char *name, const char *version) {
    web.webkit_settings_set_user_agent_with_application_details(OBJ(settings), name, version);
}

int32_t sinty_web_settings_feature(uint64_t settings, const char *identifier, int32_t enabled) {
    void *list = web.webkit_settings_get_all_features();
    int found = 0;
    for (size_t i = 0; i < web.webkit_feature_list_get_length(list); i++) {
        void *feature = web.webkit_feature_list_get(list, i);
        if (strcmp(web.webkit_feature_get_identifier(feature), identifier) != 0) continue;
        web.webkit_settings_set_feature_enabled(OBJ(settings), feature, enabled);
        found = 1;
    }
    web.webkit_feature_list_unref(list);
    return found;
}

static void on_download(void *session, void *download, void *data);

uint64_t sinty_web_session_new(const char *data_directory, const char *cache_directory) {
    if (web_display() == NULL) return 0;
    void *session = data_directory != NULL ? web.webkit_network_session_new(data_directory, cache_directory) : web.webkit_network_session_new_ephemeral();
    web_connect(session, "download-started", on_download, NULL);
    return NUM(session);
}

uint64_t sinty_web_session_default(void) {
    static void *session;
    if (web_display() == NULL) return 0;
    if (session == NULL) {
        session = web.webkit_network_session_get_default();
        web_connect(session, "download-started", on_download, NULL);
    }
    return NUM(web.g_object_ref(session));
}

int32_t sinty_web_session_ephemeral(uint64_t session) {
    return web.webkit_network_session_is_ephemeral(OBJ(session));
}

void sinty_web_session_set(uint64_t session, int32_t kind, int32_t value) {
    void *object = OBJ(session);
    if (kind == 0) web.webkit_network_session_set_itp_enabled(object, value);
    if (kind == 1) web.webkit_network_session_set_persistent_credential_storage_enabled(object, value);
    if (kind == 2) web.webkit_website_data_manager_set_favicons_enabled(web.webkit_network_session_get_website_data_manager(object), value);
    if (kind == 3) web.webkit_cookie_manager_set_accept_policy(web.webkit_network_session_get_cookie_manager(object), value);
    if (kind == 4) web.webkit_network_session_set_tls_errors_policy(object, value);
}

void sinty_web_session_cookies(uint64_t session, const char *path, int32_t sqlite) {
    web.webkit_cookie_manager_set_persistent_storage(web.webkit_network_session_get_cookie_manager(OBJ(session)), path, sqlite);
}

void sinty_web_session_proxy(uint64_t session, int32_t mode, const char *address, const char *ignored) {
    void *settings = NULL;
    char **hosts = split(ignored);
    if (mode == 2) settings = web.webkit_network_proxy_settings_new(address, (const char *const *) hosts);
    web.webkit_network_session_set_proxy_settings(OBJ(session), mode, settings);
    if (settings != NULL) web.webkit_network_proxy_settings_free(settings);
    web.g_strfreev(hosts);
}

void sinty_web_memory(uint32_t limit, double conservative, double strict, double kill, double poll, int32_t network) {
    if (!web_load()) return;
    void *settings = web.webkit_memory_pressure_settings_new();
    web.webkit_memory_pressure_settings_set_memory_limit(settings, limit);
    web.webkit_memory_pressure_settings_set_kill_threshold(settings, kill);
    web.webkit_memory_pressure_settings_set_strict_threshold(settings, strict);
    web.webkit_memory_pressure_settings_set_conservative_threshold(settings, conservative);
    if (poll > 0) web.webkit_memory_pressure_settings_set_poll_interval(settings, poll);
    if (network) web.webkit_network_session_set_memory_pressure_settings(settings);
    web.webkit_memory_pressure_settings_free(settings);
}

static void on_automation(void *context, void *session, void *data);

static void on_origins(void *context, void *data) {
    (void) data;
    web_emit(context, WEB_EVENT_ORIGINS, NULL);
}

static void watch_context(void *context) {
    web_connect(context, "initialize-notification-permissions", on_origins, NULL);
    web_connect(context, "automation-started", on_automation, NULL);
}

uint64_t sinty_web_context_default(void) {
    static void *context;
    if (web_display() == NULL) return 0;
    if (context == NULL) {
        context = web.webkit_web_context_get_default();
        watch_context(context);
    }
    return NUM(web.g_object_ref(context));
}

uint64_t sinty_web_context_new(uint32_t limit, double conservative, double strict, double kill, double poll, const char *time_zone) {
    void *context;
    if (web_display() == NULL) return 0;
    void *settings = NULL;
    if (limit > 0) {
        settings = web.webkit_memory_pressure_settings_new();
        web.webkit_memory_pressure_settings_set_memory_limit(settings, limit);
        web.webkit_memory_pressure_settings_set_kill_threshold(settings, kill);
        web.webkit_memory_pressure_settings_set_strict_threshold(settings, strict);
        web.webkit_memory_pressure_settings_set_conservative_threshold(settings, conservative);
        if (poll > 0) web.webkit_memory_pressure_settings_set_poll_interval(settings, poll);
    }
    context = web.g_object_new(web.webkit_web_context_get_type(), "time-zone-override", time_zone, settings != NULL ? "memory-pressure-settings" : NULL,
                               settings, NULL);
    if (settings != NULL) web.webkit_memory_pressure_settings_free(settings);
    watch_context(context);
    return NUM(context);
}

void sinty_web_context_set(uint64_t context, int32_t kind, int32_t value) {
    if (kind == 0) web.webkit_web_context_set_cache_model(OBJ(context), value);
    if (kind == 1) web.webkit_web_context_set_spell_checking_enabled(OBJ(context), value);
    if (kind == 2) web.webkit_web_context_set_automation_allowed(OBJ(context), value);
}

uint64_t sinty_web_context_automation(uint64_t context) {
    return NUM(web.webkit_web_context_get_network_session_for_automation(OBJ(context)));
}

void sinty_web_context_languages(uint64_t context, int32_t spelling, const char *languages) {
    char **parts = web.g_strsplit(languages, "\n", -1);
    if (spelling) web.webkit_web_context_set_spell_checking_languages(OBJ(context), (const char *const *) parts);
    else web.webkit_web_context_set_preferred_languages(OBJ(context), (const char *const *) parts);
    web.g_strfreev(parts);
}

static web_list *origins(const char *lines) {
    web_list *list = NULL;
    char **parts = split(lines);
    for (int i = 0; parts != NULL && parts[i] != NULL; i++)
        if (parts[i][0] != 0) list = web.g_list_append(list, web.webkit_security_origin_new_for_uri(parts[i]));
    web.g_strfreev(parts);
    return list;
}

void sinty_web_context_origins(uint64_t context, const char *allowed, const char *denied) {
    web_list *yes = origins(allowed);
    web_list *no = origins(denied);
    web.webkit_web_context_initialize_notification_permissions(OBJ(context), yes, no);
    web.g_list_free_full(yes, (web_callback) web.webkit_security_origin_unref);
    web.g_list_free_full(no, (web_callback) web.webkit_security_origin_unref);
}

static void on_scheme(void *request, void *data) {
    web_detail detail = { .text = { NULL } };
    detail.text[0] = web.webkit_uri_scheme_request_get_uri(request);
    detail.text[1] = web.webkit_uri_scheme_request_get_path(request);
    detail.text[2] = web.webkit_uri_scheme_request_get_http_method(request);
    detail.text[3] = data;
    detail.object[0] = web.g_object_ref(request);
    detail.object[1] = web_page_of(web.webkit_uri_scheme_request_get_web_view(request));
    if (web_emit(NULL, WEB_EVENT_SCHEME, &detail) == 0) web.g_object_unref(request);
}

void sinty_web_context_scheme(uint64_t context, const char *scheme) {
    web.webkit_web_context_register_uri_scheme(OBJ(context), scheme, (web_callback) on_scheme, web.g_strdup(scheme), (web_callback) web.g_free);
}

void sinty_web_context_trust(uint64_t context, const char *scheme) {
    void *security = web.webkit_web_context_get_security_manager(OBJ(context));
    web.webkit_security_manager_register_uri_scheme_as_secure(security, scheme);
    web.webkit_security_manager_register_uri_scheme_as_cors_enabled(security, scheme);
}

void sinty_web_scheme_finish(uint64_t request, const uint8_t *data, uint64_t size, const char *mime, const char *policy, int32_t status) {
    void *bytes = web.g_bytes_new(data, size);
    void *stream = web.g_memory_input_stream_new_from_bytes(bytes);
    void *response = web.webkit_uri_scheme_response_new(stream, (int64_t) size);
    web.webkit_uri_scheme_response_set_content_type(response, mime);
    web.webkit_uri_scheme_response_set_status(response, (unsigned) status, NULL);
    if (policy != NULL) {
        void *headers = web.soup_message_headers_new(1);
        web.soup_message_headers_append(headers, "Content-Security-Policy", policy);
        web.webkit_uri_scheme_response_set_http_headers(response, headers);
    }
    web.webkit_uri_scheme_request_finish_with_response(OBJ(request), response);
    web.g_object_unref(response);
    web.g_object_unref(stream);
    web.g_bytes_unref(bytes);
    web.g_object_unref(OBJ(request));
}

void sinty_web_scheme_fail(uint64_t request, const char *message) {
    web_error *error = web.g_error_new_literal(web.g_quark_from_string("sinty-web"), 1, message);
    web.webkit_uri_scheme_request_finish_error(OBJ(request), error);
    web.g_error_free(error);
    web.g_object_unref(OBJ(request));
}

uint64_t sinty_web_content_new(void) {
    if (web_display() == NULL) return 0;
    return NUM(web.webkit_user_content_manager_new());
}

uint64_t sinty_web_content_script(uint64_t content, const char *source, int32_t frames, int32_t time, const char *world, const char *allowed,
                                  const char *blocked) {
    char **yes = split(allowed);
    char **no = split(blocked);
    void *script = world != NULL ? web.webkit_user_script_new_for_world(source, frames, time, world, (const char *const *) yes, (const char *const *) no)
                                 : web.webkit_user_script_new(source, frames, time, (const char *const *) yes, (const char *const *) no);
    if (content != 0) web.webkit_user_content_manager_add_script(OBJ(content), script);
    web.g_strfreev(yes);
    web.g_strfreev(no);
    return NUM(script);
}

uint64_t sinty_web_content_style(uint64_t content, const char *source, int32_t frames, int32_t level, const char *world, const char *allowed,
                                 const char *blocked) {
    char **yes = split(allowed);
    char **no = split(blocked);
    void *style = world != NULL
                      ? web.webkit_user_style_sheet_new_for_world(source, frames, level, world, (const char *const *) yes, (const char *const *) no)
                      : web.webkit_user_style_sheet_new(source, frames, level, (const char *const *) yes, (const char *const *) no);
    if (content != 0) web.webkit_user_content_manager_add_style_sheet(OBJ(content), style);
    web.g_strfreev(yes);
    web.g_strfreev(no);
    return NUM(style);
}

void sinty_web_content_share(uint64_t content, uint64_t entry, int32_t style) {
    if (style) web.webkit_user_content_manager_add_style_sheet(OBJ(content), web.webkit_user_style_sheet_ref(OBJ(entry)));
    else web.webkit_user_content_manager_add_script(OBJ(content), web.webkit_user_script_ref(OBJ(entry)));
}

void sinty_web_content_remove(uint64_t content, uint64_t entry, int32_t style) {
    if (style) {
        if (content != 0) web.webkit_user_content_manager_remove_style_sheet(OBJ(content), OBJ(entry));
        web.webkit_user_style_sheet_unref(OBJ(entry));
    } else {
        if (content != 0) web.webkit_user_content_manager_remove_script(OBJ(content), OBJ(entry));
        web.webkit_user_script_unref(OBJ(entry));
    }
}

void sinty_web_content_clear(uint64_t content, int32_t kind) {
    if (kind == 0) web.webkit_user_content_manager_remove_all_scripts(OBJ(content));
    if (kind == 1) web.webkit_user_content_manager_remove_all_style_sheets(OBJ(content));
    if (kind == 2) web.webkit_user_content_manager_remove_all_filters(OBJ(content));
}

typedef struct {
    void *content;
    char *name;
    char *world;
} channel;

static void value_detail(web_detail *detail, void *value, char **text, char **json) {
    int type = 0;
    *text = NULL;
    *json = NULL;
    if (value == NULL) return;
    if (web.jsc_value_is_null(value)) type = 1;
    else if (web.jsc_value_is_boolean(value)) type = 2;
    else if (web.jsc_value_is_number(value)) type = 3;
    else if (web.jsc_value_is_string(value)) type = 4;
    else if (web.jsc_value_is_array(value)) type = 5;
    else if (web.jsc_value_is_function(value)) type = 7;
    else if (web.jsc_value_is_object(value)) type = 6;
    if (type != 0) *text = web.jsc_value_to_string(value);
    if (type != 0 && type != 7) *json = web.jsc_value_to_json(value, 0);
    detail->text[0] = *text;
    detail->text[1] = *json;
    detail->number[0] = type;
    if (type == 2) detail->number[1] = web.jsc_value_to_boolean(value);
    if (type == 3) detail->number[1] = web.jsc_value_to_double(value);
}

static void on_message(void *content, void *value, channel *into) {
    web_detail detail = { .text = { NULL } };
    char *text;
    char *json;
    value_detail(&detail, value, &text, &json);
    detail.text[2] = into->name;
    detail.text[3] = into->world;
    web_emit(content, WEB_EVENT_MESSAGE, &detail);
    web.g_free(text);
    web.g_free(json);
}

typedef struct {
    void *reply;
    void *context;
} pending_reply;

static int on_message_reply(void *content, void *value, void *reply, channel *into) {
    web_detail detail = { .text = { NULL } };
    char *text;
    char *json;
    pending_reply *pending = calloc(1, sizeof *pending);
    pending->reply = web.webkit_script_message_reply_ref(reply);
    pending->context = web.g_object_ref(web.jsc_value_get_context(value));
    value_detail(&detail, value, &text, &json);
    detail.text[2] = into->name;
    detail.text[3] = into->world;
    detail.object[0] = pending;
    int64_t handled = web_emit(content, WEB_EVENT_MESSAGE_REPLY, &detail);
    web.g_free(text);
    web.g_free(json);
    if (handled != 0) return 1;
    web.webkit_script_message_reply_unref(pending->reply);
    web.g_object_unref(pending->context);
    free(pending);
    return 0;
}

void sinty_web_reply(uint64_t handle, const char *json, const char *error) {
    pending_reply *pending = OBJ(handle);
    if (error != NULL) {
        web.webkit_script_message_reply_return_error_message(pending->reply, error);
    } else {
        void *value = json != NULL ? web.jsc_value_new_from_json(pending->context, json) : web.jsc_value_new_undefined(pending->context);
        web.webkit_script_message_reply_return_value(pending->reply, value);
        web.g_object_unref(value);
    }
    web.webkit_script_message_reply_unref(pending->reply);
    web.g_object_unref(pending->context);
    free(pending);
}

char *sinty_web_reply_location(uint64_t handle) {
    pending_reply *pending = OBJ(handle);
    void *value = web.jsc_context_evaluate(pending->context, "location.href", -1);
    char *address = web.jsc_value_to_string(value);
    web.g_object_unref(value);
    return address;
}

static void free_channel(channel *into, void *closure) {
    (void) closure;
    web.g_free(into->name);
    web.g_free(into->world);
    free(into);
}

int32_t sinty_web_content_listen(uint64_t content, const char *name, const char *world, int32_t replies) {
    channel *into = calloc(1, sizeof *into);
    into->content = OBJ(content);
    into->name = web.g_strdup(name);
    into->world = web.g_strdup(world);
    char *signal = web.g_strconcat(replies ? "script-message-with-reply-received::" : "script-message-received::", name, NULL);
    unsigned long id = web.g_signal_connect_data(OBJ(content), signal, replies ? (web_callback) on_message_reply : (web_callback) on_message, into,
                                                 (web_callback) free_channel, 0);
    web.g_free(signal);
    int ok = replies ? web.webkit_user_content_manager_register_script_message_handler_with_reply(OBJ(content), name, world)
                     : web.webkit_user_content_manager_register_script_message_handler(OBJ(content), name, world);
    if (!ok) web.g_signal_handler_disconnect(OBJ(content), id);
    return ok;
}

void sinty_web_content_unlisten(uint64_t content, const char *name, const char *world) {
    web.webkit_user_content_manager_unregister_script_message_handler(OBJ(content), name, world);
    for (int i = 0; i < 2; i++) {
        size_t type = web.webkit_user_content_manager_get_type();
        unsigned id = web.g_signal_lookup(i ? "script-message-with-reply-received" : "script-message-received", type);
        web.g_signal_handlers_disconnect_matched(OBJ(content), 1 | 2, id, web.g_quark_from_string(name), NULL, NULL, NULL);
    }
}

void sinty_web_content_drop_filter(uint64_t content, const char *name) {
    web.webkit_user_content_manager_remove_filter_by_id(OBJ(content), name);
}

void sinty_web_content_filter(uint64_t content, uint64_t filter, int32_t add) {
    if (add) web.webkit_user_content_manager_add_filter(OBJ(content), OBJ(filter));
    else web.webkit_user_content_manager_remove_filter(OBJ(content), OBJ(filter));
}

void sinty_web_filter_release(uint64_t filter) {
    web.webkit_user_content_filter_unref(OBJ(filter));
}

uint64_t sinty_web_filter_store(const char *path) {
    if (web_display() == NULL) return 0;
    return NUM(web.webkit_user_content_filter_store_new(path));
}

typedef struct {
    uint64_t token;
    int kind;
} waiting;

static void *wait_for(uint64_t token, int kind) {
    waiting *entry = calloc(1, sizeof *entry);
    entry->token = token;
    entry->kind = kind;
    return entry;
}

static void finish(waiting *entry, int kind, web_detail *detail, web_error *error) {
    if (error != NULL) {
        detail->text[2] = error->message;
        detail->text[3] = web.g_quark_to_string(error->domain);
        detail->number[9] = error->code;
    }
    detail->number[8] = error == NULL;
    web_emit(OBJ(entry->token), kind, detail);
    if (error != NULL) web.g_error_free(error);
    free(entry);
}

static void filter_done(void *store, void *result, void *data) {
    waiting *entry = data;
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    char *names = NULL;
    if (entry->kind == 0) detail.object[0] = web.webkit_user_content_filter_store_load_finish(store, result, &error);
    if (entry->kind == 1) detail.object[0] = web.webkit_user_content_filter_store_save_finish(store, result, &error);
    if (entry->kind == 2) web.webkit_user_content_filter_store_remove_finish(store, result, &error);
    if (entry->kind == 3) {
        char **found = web.webkit_user_content_filter_store_fetch_identifiers_finish(store, result);
        names = join(found);
        web.g_strfreev(found);
        detail.text[0] = names;
    }
    finish(entry, WEB_EVENT_FILTER, &detail, error);
    web.g_free(names);
}

void sinty_web_filter(uint64_t store, int32_t kind, const char *name, const char *source, uint64_t token) {
    void *entry = wait_for(token, kind);
    web_callback done = (web_callback) filter_done;
    if (kind == 0) web.webkit_user_content_filter_store_load(OBJ(store), name, NULL, done, entry);
    if (kind == 1) {
        void *bytes = web.g_bytes_new(source, strlen(source));
        web.webkit_user_content_filter_store_save(OBJ(store), name, bytes, NULL, done, entry);
        web.g_bytes_unref(bytes);
    }
    if (kind == 2) web.webkit_user_content_filter_store_remove(OBJ(store), name, NULL, done, entry);
    if (kind == 3) web.webkit_user_content_filter_store_fetch_identifiers(OBJ(store), NULL, done, entry);
}

static void evaluated(void *view, void *result, void *data) {
    waiting *entry = data;
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    char *text;
    char *json;
    void *value = entry->kind ? web.webkit_web_view_call_async_javascript_function_finish(view, result, &error)
                              : web.webkit_web_view_evaluate_javascript_finish(view, result, &error);
    value_detail(&detail, value, &text, &json);
    finish(entry, WEB_EVENT_EVALUATED, &detail, error);
    web.g_free(text);
    web.g_free(json);
    if (value != NULL) web.g_object_unref(value);
}

void sinty_web_evaluate(uint64_t page, const char *script, const char *world, const char *source, uint64_t token) {
    web.webkit_web_view_evaluate_javascript(PAGE(page)->view, script, -1, world, source, NULL, (web_callback) evaluated, wait_for(token, 0));
}

void sinty_web_call(uint64_t page, const char *body, const char *names, const char *values, const char *world, uint64_t token) {
    void *arguments = NULL;
    char **keys = split(names);
    if (keys != NULL) {
        char **texts = web.g_strsplit(values, "\x1f", -1);
        void *dictionary = web.g_variant_dict_new(NULL);
        for (int i = 0; keys[i] != NULL && texts[i] != NULL; i++) web.g_variant_dict_insert_value(dictionary, keys[i], web.g_variant_new_string(texts[i]));
        arguments = web.g_variant_dict_end(dictionary);
        web.g_variant_dict_unref(dictionary);
        web.g_strfreev(texts);
    }
    web.webkit_web_view_call_async_javascript_function(PAGE(page)->view, body, -1, arguments, world, NULL, NULL, (web_callback) evaluated,
                                                       wait_for(token, 1));
    web.g_strfreev(keys);
}

static void image_detail(web_detail *detail, void *image) {
    size_t size = 0;
    detail->object[0] = (void *) web.g_bytes_get_data(web.webkit_image_as_bytes(image), &size);
    detail->number[0] = web.webkit_image_get_width(image);
    detail->number[1] = web.webkit_image_get_height(image);
    detail->number[2] = web.webkit_image_get_stride(image);
    detail->number[3] = (double) size;
}

static void snapshot_done(void *view, void *result, void *data) {
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    void *image = web.webkit_web_view_get_snapshot_finish(view, result, &error);
    if (image != NULL) image_detail(&detail, image);
    finish(data, WEB_EVENT_SNAPSHOT, &detail, error);
    if (image != NULL) web.g_object_unref(image);
}

void sinty_web_snapshot(uint64_t page, int32_t region, int32_t options, uint64_t token) {
    web.webkit_web_view_get_snapshot(PAGE(page)->view, region, options, NULL, (web_callback) snapshot_done, wait_for(token, 0));
}

static void *best_icon(void *list) {
    void *best = NULL;
    for (size_t i = 0; list != NULL && i < web.webkit_image_list_get_length(list); i++) {
        void *image = web.webkit_image_list_get(list, i);
        if (best == NULL || web.webkit_image_get_width(image) > web.webkit_image_get_width(best)) best = image;
    }
    return best;
}

static void icons_done(void *database, void *result, void *data) {
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    void *list = web.webkit_favicon_database_get_page_icons_finish(database, result, &error);
    void *image = best_icon(list);
    if (image != NULL) image_detail(&detail, image);
    finish(data, WEB_EVENT_ICONS, &detail, error);
    if (list != NULL) web.webkit_image_list_unref(list);
}

void sinty_web_icons(uint64_t session, const char *uri, uint64_t token) {
    void *database = web.webkit_website_data_manager_get_favicon_database(web.webkit_network_session_get_website_data_manager(OBJ(session)));
    if (database == NULL) {
        finish(wait_for(token, 0), WEB_EVENT_ICONS, &(web_detail){ .text = { NULL } }, NULL);
        return;
    }
    web.webkit_favicon_database_get_page_icons(database, uri, NULL, (web_callback) icons_done, wait_for(token, 0));
}

void sinty_web_page_icon(uint64_t page, uint64_t token) {
    web_detail detail = { .text = { NULL } };
    void *image = best_icon(web.webkit_web_view_get_page_icons(PAGE(page)->view));
    if (image != NULL) image_detail(&detail, image);
    finish(wait_for(token, 0), WEB_EVENT_ICONS, &detail, NULL);
}

static void resource_done(void *resource, void *result, void *data) {
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    size_t size = 0;
    void *response = web.webkit_web_resource_get_response(resource);
    void *bytes = web.webkit_web_resource_get_data_finish(resource, result, &size, &error);
    detail.object[0] = bytes;
    detail.number[3] = (double) size;
    if (response != NULL) detail.text[0] = web.webkit_uri_response_get_mime_type(response);
    detail.text[1] = web.webkit_web_resource_get_uri(resource);
    finish(data, WEB_EVENT_RESOURCE, &detail, error);
    web.g_free(bytes);
}

int32_t sinty_web_resource(uint64_t page, uint64_t token) {
    void *resource = web.webkit_web_view_get_main_resource(PAGE(page)->view);
    if (resource == NULL) return 0;
    web.webkit_web_resource_get_data(resource, NULL, (web_callback) resource_done, wait_for(token, 0));
    return 1;
}

static void saved(void *view, void *result, void *data) {
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    web.webkit_web_view_save_to_file_finish(view, result, &error);
    finish(data, WEB_EVENT_RESOURCE, &detail, error);
}

void sinty_web_save(uint64_t page, const char *path, uint64_t token) {
    void *file = web.g_file_new_for_path(path);
    web.webkit_web_view_save_to_file(PAGE(page)->view, file, 0, NULL, (web_callback) saved, wait_for(token, 0));
    web.g_object_unref(file);
}

static void command_checked(void *view, void *result, void *data) {
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    detail.number[0] = web.webkit_web_view_can_execute_editing_command_finish(view, result, &error);
    finish(data, WEB_EVENT_RESOURCE, &detail, error);
}

void sinty_web_can_command(uint64_t page, const char *command, uint64_t token) {
    web.webkit_web_view_can_execute_editing_command(PAGE(page)->view, command, NULL, (web_callback) command_checked, wait_for(token, 0));
}

static void data_done(void *manager, void *result, void *data) {
    waiting *entry = data;
    web_detail detail = { .text = { NULL } };
    web_error *error = NULL;
    char *listing = NULL;
    if (entry->kind == 0) web.webkit_website_data_manager_clear_finish(manager, result, &error);
    if (entry->kind == 2) web.webkit_website_data_manager_remove_finish(manager, result, &error);
    if (entry->kind == 1) {
        void *text = web.g_string_new(NULL);
        web_list *found = web.webkit_website_data_manager_fetch_finish(manager, result, &error);
        for (web_list *at = found; at != NULL; at = at->next) {
            char line[64];
            int types = web.webkit_website_data_get_types(at->data);
            web.g_string_append_len(text, web.webkit_website_data_get_name(at->data), -1);
            web.g_snprintf(line, sizeof line, "\t%d\t%llu\n", types, (unsigned long long) web.webkit_website_data_get_size(at->data, types));
            web.g_string_append_len(text, line, -1);
        }
        web.g_list_free_full(found, (web_callback) web.webkit_website_data_unref);
        listing = web.g_string_free(text, 0);
        detail.text[0] = listing;
    }
    finish(entry, WEB_EVENT_RESOURCE, &detail, error);
    web.g_free(listing);
}

void sinty_web_data(uint64_t session, int32_t kind, int32_t types, int64_t span, uint64_t token) {
    void *manager = web.webkit_network_session_get_website_data_manager(OBJ(session));
    if (kind == 0) web.webkit_website_data_manager_clear(manager, types, span, NULL, (web_callback) data_done, wait_for(token, 0));
    if (kind == 1) web.webkit_website_data_manager_fetch(manager, types, NULL, (web_callback) data_done, wait_for(token, 1));
}

typedef struct {
    waiting *entry;
    char *name;
    int types;
} removal;

static void removal_listed(void *manager, void *result, void *data) {
    removal *wanted = data;
    web_error *error = NULL;
    web_list *chosen = NULL;
    web_list *found = web.webkit_website_data_manager_fetch_finish(manager, result, &error);
    for (web_list *at = found; at != NULL; at = at->next)
        if (strcmp(web.webkit_website_data_get_name(at->data), wanted->name) == 0) chosen = web.g_list_append(chosen, at->data);
    if (chosen != NULL) {
        web.webkit_website_data_manager_remove(manager, wanted->types, chosen, NULL, (web_callback) data_done, wanted->entry);
        if (error != NULL) web.g_error_free(error);
    } else {
        finish(wanted->entry, WEB_EVENT_RESOURCE, &(web_detail){ .text = { NULL } }, error);
    }
    web.g_list_free(chosen);
    web.g_list_free_full(found, (web_callback) web.webkit_website_data_unref);
    web.g_free(wanted->name);
    free(wanted);
}

void sinty_web_data_remove(uint64_t session, const char *name, int32_t types, uint64_t token) {
    removal *wanted = calloc(1, sizeof *wanted);
    wanted->entry = wait_for(token, 2);
    wanted->name = web.g_strdup(name);
    wanted->types = types;
    web.webkit_website_data_manager_fetch(web.webkit_network_session_get_website_data_manager(OBJ(session)), types, NULL, (web_callback) removal_listed,
                                          wanted);
}

static int download_destination(void *download, const char *suggested, void *data) {
    web_detail detail = { .text = { NULL } };
    void *response = web.webkit_download_get_response(download);
    (void) data;
    detail.text[0] = suggested;
    detail.object[0] = download;
    if (response != NULL) {
        detail.text[1] = web.webkit_uri_response_get_mime_type(response);
        detail.number[0] = (double) web.webkit_uri_response_get_content_length(response);
    }
    return web_emit(download, WEB_EVENT_DOWNLOAD_DESTINATION, &detail) != 0;
}

static void download_created(void *download, const char *path, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.text[0] = path;
    detail.object[0] = download;
    web_emit(download, WEB_EVENT_DOWNLOAD_CREATED, &detail);
}

static void download_received(void *download, uint64_t length, void *data) {
    web_detail detail = { .text = { NULL } };
    void *response = web.webkit_download_get_response(download);
    (void) length;
    (void) data;
    detail.object[0] = download;
    detail.number[0] = web.webkit_download_get_estimated_progress(download);
    detail.number[1] = (double) web.webkit_download_get_received_data_length(download);
    detail.number[2] = web.webkit_download_get_elapsed_time(download);
    if (response != NULL) detail.number[3] = (double) web.webkit_uri_response_get_content_length(response);
    web_emit(download, WEB_EVENT_DOWNLOAD_PROGRESS, &detail);
}

static void download_finished(void *download, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.object[0] = download;
    detail.text[0] = web.webkit_download_get_destination(download);
    detail.number[1] = (double) web.webkit_download_get_received_data_length(download);
    web_emit(download, WEB_EVENT_DOWNLOAD_FINISHED, &detail);
}

static void download_failed(void *download, web_error *error, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.object[0] = download;
    detail.text[0] = error->message;
    detail.number[0] = error->code;
    web_emit(download, WEB_EVENT_DOWNLOAD_FAILED, &detail);
}

static void on_download(void *session, void *download, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    void *view = web.webkit_download_get_web_view(download);
    void *request = web.webkit_download_get_request(download);
    web_connect(download, "decide-destination", download_destination, NULL);
    web_connect(download, "created-destination", download_created, NULL);
    web_connect(download, "received-data", download_received, NULL);
    web_connect(download, "finished", download_finished, NULL);
    web_connect(download, "failed", download_failed, NULL);
    detail.text[0] = request != NULL ? web.webkit_uri_request_get_uri(request) : NULL;
    detail.object[0] = download;
    detail.object[1] = view != NULL ? web_page_of(view) : NULL;
    web_emit(session, WEB_EVENT_DOWNLOAD, &detail);
}

uint64_t sinty_web_download(uint64_t session, uint64_t page, const char *uri) {
    if (page != 0) return NUM(web.webkit_web_view_download_uri(PAGE(page)->view, uri));
    return NUM(web.webkit_network_session_download_uri(OBJ(session), uri));
}

void sinty_web_download_to(uint64_t download, const char *path, int32_t overwrite) {
    web.webkit_download_set_allow_overwrite(OBJ(download), overwrite);
    web.webkit_download_set_destination(OBJ(download), path);
}

void sinty_web_download_cancel(uint64_t download) {
    web.webkit_download_cancel(OBJ(download));
}

static void *automation_view(void *session, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.text[0] = web.webkit_automation_session_get_id(session);
    detail.object[0] = session;
    web_page *page = OBJ(web_emit(session, WEB_EVENT_AUTOMATION_VIEW, &detail));
    return page != NULL ? page->view : NULL;
}

static void automation_closed(void *session, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.number[0] = 1;
    detail.object[0] = session;
    web_emit(session, WEB_EVENT_AUTOMATION, &detail);
}

static void on_automation(void *context, void *session, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    web_connect(session, "create-web-view", automation_view, NULL);
    web_connect(session, "will-close", automation_closed, NULL);
    detail.text[0] = web.webkit_automation_session_get_id(session);
    detail.object[0] = session;
    web_emit(context, WEB_EVENT_AUTOMATION, &detail);
}

void sinty_web_automation_info(uint64_t session, const char *name, uint32_t major, uint32_t minor, uint32_t micro) {
    void *info = web.webkit_application_info_new();
    web.webkit_application_info_set_name(info, name);
    web.webkit_application_info_set_version(info, major, minor, micro);
    web.webkit_automation_session_set_application_info(OBJ(session), info);
    web.webkit_application_info_unref(info);
}

typedef struct {
    int count;
    int capacity;
    void **fonts;
} font_set;

char *sinty_web_fonts(void) {
    void *names = web.g_string_new(NULL);
    void *pattern = web.FcPatternCreate();
    void *wanted = web.FcObjectSetCreate();
    web.FcObjectSetAdd(wanted, "family");
    font_set *found = web.FcFontList(NULL, pattern, wanted);
    for (int i = 0; found != NULL && i < found->count; i++) {
        unsigned char *family = NULL;
        if (web.FcPatternGetString(found->fonts[i], "family", 0, &family) != 0) continue;
        web.g_string_append_len(names, (const char *) family, -1);
        web.g_string_append_len(names, "\n", 1);
    }
    if (found != NULL) web.FcFontSetDestroy(found);
    web.FcObjectSetDestroy(wanted);
    web.FcPatternDestroy(pattern);
    return web.g_string_free(names, 0);
}
