#define _GNU_SOURCE
#include "engine.h"

#include <stdlib.h>
#include <string.h>

#define OBJ(value) ((void *) (uintptr_t) (value))
#define NUM(value) ((uint64_t) (uintptr_t) (value))

static web_page *pages;

web_page *web_page_first(void) {
    return pages;
}

web_page *web_page_of(void *view) {
    for (web_page *page = pages; page != NULL; page = page->next)
        if (page->view == view || page->target == view) return page;
    return NULL;
}

static void on_load(void *view, int event, web_page *page) {
    web_detail detail = { .text = { NULL } };
    detail.text[0] = web.webkit_web_view_get_uri(view);
    detail.number[0] = event;
    web_emit(page, WEB_EVENT_LOAD, &detail);
}

static void on_notify(void *view, void **spec, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.text[0] = (const char *) spec[1];
    web_emit(page, WEB_EVENT_NOTIFY, &detail);
}

static int on_failed(void *view, int event, const char *uri, web_error *error, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.text[0] = uri;
    detail.text[1] = error->message;
    detail.text[2] = web.g_quark_to_string(error->domain);
    detail.number[0] = event;
    detail.number[1] = error->code;
    return web_emit(page, WEB_EVENT_LOAD_FAILED, &detail) != 0;
}

static int on_tls(void *view, const char *uri, void *certificate, int errors, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.text[0] = uri;
    detail.number[0] = errors;
    detail.object[0] = certificate;
    if (page->certificate != NULL) web.g_object_unref(page->certificate);
    page->certificate = web.g_object_ref(certificate);
    return web_emit(page, WEB_EVENT_TLS_FAILED, &detail) != 0;
}

static void on_terminated(void *view, int reason, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.number[0] = reason;
    web_emit(page, WEB_EVENT_TERMINATED, &detail);
}

void web_navigation_detail(web_detail *detail, void *action) {
    void *request = web.webkit_navigation_action_get_request(action);
    detail->text[0] = web.webkit_uri_request_get_uri(request);
    detail->text[1] = web.webkit_navigation_action_get_frame_name(action);
    detail->text[2] = web.webkit_uri_request_get_http_method(request);
    detail->number[1] = web.webkit_navigation_action_get_navigation_type(action);
    detail->number[2] = web.webkit_navigation_action_get_modifiers(action);
    detail->number[3] = web.webkit_navigation_action_get_mouse_button(action);
    detail->number[4] = web.webkit_navigation_action_is_redirect(action);
    detail->number[5] = web.webkit_navigation_action_is_user_gesture(action);
}

static int on_policy(void *view, void *decision, int kind, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.number[0] = kind;
    detail.object[0] = decision;
    if (kind == 2) {
        void *request = web.webkit_response_policy_decision_get_request(decision);
        void *response = web.webkit_response_policy_decision_get_response(decision);
        detail.text[0] = web.webkit_uri_request_get_uri(request);
        if (response != NULL) {
            detail.text[1] = web.webkit_uri_response_get_mime_type(response);
            detail.text[2] = web.webkit_uri_response_get_suggested_filename(response);
            detail.number[3] = web.webkit_uri_response_get_status_code(response);
            detail.number[4] = (double) web.webkit_uri_response_get_content_length(response);
        }
        detail.number[1] = web.webkit_response_policy_decision_is_mime_type_supported(decision);
        detail.number[2] = web.webkit_response_policy_decision_is_main_frame_main_resource(decision);
    } else {
        web_navigation_detail(&detail, web.webkit_navigation_policy_decision_get_navigation_action(decision));
    }
    return web_emit(page, WEB_EVENT_POLICY, &detail) != 0;
}

void sinty_web_policy(uint64_t decision, int32_t answer) {
    static const char *names[] = {"autoplay"};
    void *object = OBJ(decision);
    if (answer == 1) web.webkit_policy_decision_use(object);
    if (answer == 2) web.webkit_policy_decision_ignore(object);
    if (answer == 3) web.webkit_policy_decision_download(object);
    if (answer >= 10) {
        web_value value = {0};
        web.g_value_init(&value, web.webkit_autoplay_policy_get_type());
        web.g_value_set_enum(&value, answer - 10);
        void *policies = web.g_object_new_with_properties(web.webkit_website_policies_get_type(), 1, names, &value);
        web.g_value_unset(&value);
        web.webkit_policy_decision_use_with_policies(object, policies);
        web.g_object_unref(policies);
    }
}

static void *on_create(void *view, void *action, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    web_navigation_detail(&detail, action);
    web_page *created = OBJ(web_emit(page, WEB_EVENT_CREATE, &detail));
    return created != NULL ? web.g_object_ref(created->view) : NULL;
}

static int permission_kind(void *request) {
    if (web_is(request, web.webkit_media_key_system_permission_request_get_type())) return 1;
    if (web_is(request, web.webkit_user_media_permission_request_get_type())) return 2;
    if (web_is(request, web.webkit_geolocation_permission_request_get_type())) return 3;
    if (web_is(request, web.webkit_notification_permission_request_get_type())) return 4;
    if (web_is(request, web.webkit_pointer_lock_permission_request_get_type())) return 5;
    if (web_is(request, web.webkit_device_info_permission_request_get_type())) return 6;
    if (web_is(request, web.webkit_website_data_access_permission_request_get_type())) return 7;
    return 0;
}

static int on_permission(void *view, void *request, web_page *page) {
    web_detail detail = { .text = { NULL } };
    int kind = permission_kind(request);
    detail.text[0] = web.webkit_web_view_get_uri(view);
    detail.object[0] = request;
    detail.number[0] = kind;
    if (kind == 2) {
        detail.number[1] = web.webkit_user_media_permission_is_for_audio_device(request);
        detail.number[2] = web.webkit_user_media_permission_is_for_video_device(request);
        detail.number[3] = web.webkit_user_media_permission_is_for_display_device(request);
    }
    if (kind == 7) {
        detail.text[1] = web.webkit_website_data_access_permission_request_get_requesting_domain(request);
        detail.text[2] = web.webkit_website_data_access_permission_request_get_current_domain(request);
    }
    web.g_object_ref(request);
    if (web_emit(page, WEB_EVENT_PERMISSION, &detail) != 0) return 1;
    web.g_object_unref(request);
    return 0;
}

void sinty_web_permission(uint64_t request, int32_t allow) {
    if (allow) web.webkit_permission_request_allow(OBJ(request));
    else web.webkit_permission_request_deny(OBJ(request));
    web.g_object_unref(OBJ(request));
}

static int on_enter_fullscreen(void *view, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.number[0] = 1;
    return web_emit(page, WEB_EVENT_FULLSCREEN, &detail) != 0;
}

static int on_leave_fullscreen(void *view, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    return web_emit(page, WEB_EVENT_FULLSCREEN, &detail) != 0;
}

static void hit_detail(web_detail *detail, void *hit) {
    if (hit == NULL) return;
    if (web.webkit_hit_test_result_context_is_link(hit)) detail->text[0] = web.webkit_hit_test_result_get_link_uri(hit);
    if (web.webkit_hit_test_result_context_is_image(hit)) detail->text[1] = web.webkit_hit_test_result_get_image_uri(hit);
    if (web.webkit_hit_test_result_context_is_media(hit)) detail->text[2] = web.webkit_hit_test_result_get_media_uri(hit);
    detail->text[3] = web.webkit_hit_test_result_get_link_label(hit);
    detail->number[0] = web.webkit_hit_test_result_get_context(hit);
}

static int on_context_menu(void *view, void *menu, void *hit, web_page *page) {
    web_detail detail = { .text = { NULL } };
    int x = 0;
    int y = 0;
    (void) view;
    hit_detail(&detail, hit);
    if (web.webkit_context_menu_get_position(menu, &x, &y)) detail.number[1] = 1;
    detail.number[2] = x;
    detail.number[3] = y;
    detail.object[0] = menu;
    return web_emit(page, WEB_EVENT_CONTEXT_MENU, &detail) != 0;
}

static void on_close(void *view, web_page *page) {
    (void) view;
    web_emit(page, WEB_EVENT_CLOSE, NULL);
}

static void on_target(void *view, void *hit, unsigned modifiers, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    hit_detail(&detail, hit);
    detail.number[1] = modifiers;
    web_emit(page, WEB_EVENT_MOUSE_TARGET, &detail);
}

static void on_history(void *list, void *added, void *removed, web_page *page) {
    (void) list;
    (void) added;
    (void) removed;
    web_emit(page, WEB_EVENT_HISTORY, NULL);
}

static int on_dialog(void *view, void *dialog, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.text[0] = web.webkit_script_dialog_get_message(dialog);
    detail.number[0] = web.webkit_script_dialog_get_dialog_type(dialog);
    if (detail.number[0] == 2) detail.text[1] = web.webkit_script_dialog_prompt_get_default_text(dialog);
    detail.object[0] = web.webkit_script_dialog_ref(dialog);
    if (web_emit(page, WEB_EVENT_DIALOG, &detail) != 0) return 1;
    web.webkit_script_dialog_unref(dialog);
    return 0;
}

void sinty_web_dialog_answer(uint64_t dialog, int32_t accepted, const char *text) {
    void *object = OBJ(dialog);
    int kind = web.webkit_script_dialog_get_dialog_type(object);
    if (kind == 1 || kind == 3) web.webkit_script_dialog_confirm_set_confirmed(object, accepted);
    if (kind == 2 && accepted) web.webkit_script_dialog_prompt_set_text(object, text);
    web.webkit_script_dialog_close(object);
    web.webkit_script_dialog_unref(object);
}

static int on_authenticate(void *view, void *request, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    void *proposed = web.webkit_authentication_request_get_proposed_credential(request);
    detail.text[0] = web.webkit_authentication_request_get_host(request);
    detail.text[1] = web.webkit_authentication_request_get_realm(request);
    if (proposed != NULL) detail.text[2] = web.webkit_credential_get_username(proposed);
    detail.number[0] = web.webkit_authentication_request_get_port(request);
    detail.number[1] = web.webkit_authentication_request_get_scheme(request);
    detail.number[2] = web.webkit_authentication_request_is_retry(request);
    detail.number[3] = web.webkit_authentication_request_is_for_proxy(request);
    detail.object[0] = web.g_object_ref(request);
    int64_t handled = web_emit(page, WEB_EVENT_AUTHENTICATE, &detail);
    if (proposed != NULL) web.webkit_credential_free(proposed);
    if (handled != 0) return 1;
    web.g_object_unref(request);
    return 0;
}

void sinty_web_authenticate(uint64_t request, int32_t accepted, const char *user, const char *password, int32_t keep) {
    void *object = OBJ(request);
    if (accepted) {
        void *credential = web.webkit_credential_new(user, password, keep);
        web.webkit_authentication_request_authenticate(object, credential);
        web.webkit_credential_free(credential);
    } else {
        web.webkit_authentication_request_cancel(object);
    }
    web.g_object_unref(object);
}

static char *join(const char *const *parts) {
    void *text = web.g_string_new(NULL);
    for (int i = 0; parts != NULL && parts[i] != NULL; i++) {
        if (i > 0) web.g_string_append_len(text, "\n", 1);
        web.g_string_append_len(text, parts[i], -1);
    }
    return web.g_string_free(text, 0);
}

static char *join_fields(const web_array *fields) {
    void *text = web.g_string_new(NULL);
    for (unsigned i = 0; i < fields->length; i++) {
        if (i > 0) web.g_string_append_len(text, "\x1f", 1);
        if (fields->items[i] != NULL) web.g_string_append_len(text, fields->items[i], -1);
    }
    return web.g_string_free(text, 0);
}

static void on_submit(void *view, void *request, web_page *page) {
    web_detail detail = { .text = { NULL } };
    web_array *names = NULL;
    web_array *values = NULL;
    (void) view;
    if (!web.webkit_form_submission_request_list_text_fields(request, &names, &values)) return;
    if (names == NULL || values == NULL || names->length != values->length) return;
    char *keys = join_fields(names);
    char *contents = join_fields(values);
    detail.text[0] = keys;
    detail.text[1] = contents;
    web_emit(page, WEB_EVENT_SUBMIT, &detail);
    explicit_bzero(contents, strlen(contents));
    web.g_free(keys);
    web.g_free(contents);
}

static int on_files(void *view, void *request, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    char *types = join(web.webkit_file_chooser_request_get_mime_types(request));
    char *selected = join(web.webkit_file_chooser_request_get_selected_files(request));
    detail.text[0] = types;
    detail.text[1] = selected;
    detail.number[0] = web.webkit_file_chooser_request_get_select_multiple(request);
    detail.object[0] = web.g_object_ref(request);
    int64_t handled = web_emit(page, WEB_EVENT_FILES, &detail);
    web.g_free(types);
    web.g_free(selected);
    if (handled != 0) return 1;
    web.g_object_unref(request);
    return 0;
}

void sinty_web_choose_files(uint64_t request, const char *paths) {
    void *object = OBJ(request);
    if (paths == NULL || paths[0] == 0) {
        web.webkit_file_chooser_request_cancel(object);
    } else {
        char **parts = web.g_strsplit(paths, "\n", -1);
        web.webkit_file_chooser_request_select_files(object, (const char *const *) parts);
        web.g_strfreev(parts);
    }
    web.g_object_unref(object);
}

static int on_options(void *view, void *menu, web_rect *area, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) view;
    detail.number[0] = web.webkit_option_menu_get_n_items(menu);
    if (area != NULL) {
        detail.number[1] = area->x;
        detail.number[2] = area->y;
        detail.number[3] = area->width;
        detail.number[4] = area->height;
    }
    detail.object[0] = web.g_object_ref(menu);
    if (web_emit(page, WEB_EVENT_OPTIONS, &detail) != 0) return 1;
    web.g_object_unref(menu);
    return 0;
}

const char *sinty_web_option_text(uint64_t menu, uint32_t index, int32_t tooltip) {
    void *item = web.webkit_option_menu_get_item(OBJ(menu), index);
    return tooltip ? web.webkit_option_menu_item_get_tooltip(item) : web.webkit_option_menu_item_get_label(item);
}

int32_t sinty_web_option_flags(uint64_t menu, uint32_t index) {
    void *item = web.webkit_option_menu_get_item(OBJ(menu), index);
    int flags = web.webkit_option_menu_item_is_group_label(item) ? 1 : 0;
    if (web.webkit_option_menu_item_is_group_child(item)) flags |= 2;
    if (web.webkit_option_menu_item_is_enabled(item)) flags |= 4;
    if (web.webkit_option_menu_item_is_selected(item)) flags |= 8;
    return flags;
}

void sinty_web_option_choose(uint64_t menu, int32_t index) {
    if (index >= 0) web.webkit_option_menu_activate_item(OBJ(menu), (unsigned) index);
    else web.webkit_option_menu_close(OBJ(menu));
    web.g_object_unref(OBJ(menu));
}

static void on_notification_closed(void *notification, void *data) {
    web_detail detail = { .text = { NULL } };
    (void) data;
    detail.object[0] = notification;
    detail.number[0] = (double) web.webkit_notification_get_id(notification);
    web_emit(notification, WEB_EVENT_NOTIFICATION_CLOSED, &detail);
}

static int on_notification(void *view, void *notification, web_page *page) {
    web_detail detail = { .text = { NULL } };
    detail.text[0] = web.webkit_notification_get_title(notification);
    detail.text[1] = web.webkit_notification_get_body(notification);
    detail.text[2] = web.webkit_notification_get_tag(notification);
    detail.text[3] = web.webkit_web_view_get_uri(view);
    detail.number[0] = (double) web.webkit_notification_get_id(notification);
    detail.object[0] = web.g_object_ref(notification);
    if (web_emit(page, WEB_EVENT_NOTIFICATION, &detail) != 0) {
        web_connect(notification, "closed", on_notification_closed, NULL);
        return 1;
    }
    web.g_object_unref(notification);
    return 0;
}

void sinty_web_notification(uint64_t notification, int32_t clicked) {
    if (clicked) web.webkit_notification_clicked(OBJ(notification));
    else web.webkit_notification_close(OBJ(notification));
}

static void on_frame(void *target, void *buffer, web_page *page) {
    (void) target;
    if (page->frame != NULL) web.g_object_unref(page->frame);
    page->frame = web.g_object_ref(buffer);
    web_emit(page, WEB_EVENT_FRAME, NULL);
}

static void on_cursor(void *target, const char *name, void *bytes, unsigned width, unsigned height, unsigned stride, unsigned x,
                      unsigned y, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) target;
    detail.text[0] = name;
    detail.number[0] = width;
    detail.number[1] = height;
    detail.number[2] = stride;
    detail.number[3] = x;
    detail.number[4] = y;
    if (bytes != NULL) {
        size_t size = 0;
        detail.object[0] = (void *) web.g_bytes_get_data(bytes, &size);
        detail.number[5] = (double) size;
    }
    web_emit(page, WEB_EVENT_CURSOR, &detail);
}

static int on_toplevel_fullscreen(void *toplevel, int fullscreen, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) toplevel;
    detail.number[0] = fullscreen;
    return web_emit(page, WEB_EVENT_WINDOW_FULLSCREEN, &detail) != 0;
}

static void on_accessible(void *target, const char *plug, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) target;
    detail.text[0] = plug;
    web_emit(page, WEB_EVENT_ACCESSIBLE, &detail);
}

static void on_matches(void *finder, unsigned count, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) finder;
    detail.number[0] = 1;
    detail.number[1] = count;
    web_emit(page, WEB_EVENT_FIND, &detail);
}

static void on_found(void *finder, unsigned count, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) finder;
    detail.number[0] = 2;
    detail.number[1] = count;
    web_emit(page, WEB_EVENT_FIND, &detail);
}

static void on_missing(void *finder, web_page *page) {
    web_detail detail = { .text = { NULL } };
    (void) finder;
    web_emit(page, WEB_EVENT_FIND, &detail);
}

static void connect_page(web_page *page) {
    void *view = page->view;
    void *finder = web.webkit_web_view_get_find_controller(view);
    web_connect(view, "load-changed", on_load, page);
    web_connect(view, "notify", on_notify, page);
    web_connect(view, "load-failed", on_failed, page);
    web_connect(view, "load-failed-with-tls-errors", on_tls, page);
    web_connect(view, "web-process-terminated", on_terminated, page);
    web_connect(view, "decide-policy", on_policy, page);
    web_connect(view, "create", on_create, page);
    web_connect(view, "permission-request", on_permission, page);
    web_connect(view, "enter-fullscreen", on_enter_fullscreen, page);
    web_connect(view, "leave-fullscreen", on_leave_fullscreen, page);
    web_connect(view, "context-menu", on_context_menu, page);
    web_connect(view, "close", on_close, page);
    web_connect(view, "mouse-target-changed", on_target, page);
    web_connect(view, "script-dialog", on_dialog, page);
    web_connect(view, "authenticate", on_authenticate, page);
    web_connect(view, "run-file-chooser", on_files, page);
    web_connect(view, "show-option-menu", on_options, page);
    web_connect(view, "submit-form", on_submit, page);
    web_connect(view, "show-notification", on_notification, page);
    web_connect(web.webkit_web_view_get_back_forward_list(view), "changed", on_history, page);
    web_connect(finder, "counted-matches", on_matches, page);
    web_connect(finder, "found-text", on_found, page);
    web_connect(finder, "failed-to-find-text", on_missing, page);
}

uint64_t sinty_web_page_new(uint64_t session, uint64_t context, uint64_t manager, uint64_t settings, uint64_t related,
                            int32_t autoplay, int32_t automation) {
    const char *names[8];
    web_value values[8] = {0};
    int count = 0;
    void *policies = NULL;
    void *screen = web_display();
    if (screen == NULL) return 0;
#define OBJECT(name, type, object)                      \
    names[count] = name;                                \
    web.g_value_init(&values[count], web.type());       \
    web.g_value_set_object(&values[count], object);     \
    count++;
    OBJECT("display", wpe_display_get_type, screen)
    if (related != 0) {
        OBJECT("related-view", webkit_web_view_get_type, ((web_page *) OBJ(related))->view)
    } else {
        if (session != 0) { OBJECT("network-session", webkit_network_session_get_type, OBJ(session)) }
        if (context != 0) { OBJECT("web-context", webkit_web_context_get_type, OBJ(context)) }
    }
    if (manager != 0) { OBJECT("user-content-manager", webkit_user_content_manager_get_type, OBJ(manager)) }
    if (settings != 0) { OBJECT("settings", webkit_settings_get_type, OBJ(settings)) }
    if (autoplay >= 0) {
        const char *key[] = {"autoplay"};
        web_value value = {0};
        web.g_value_init(&value, web.webkit_autoplay_policy_get_type());
        web.g_value_set_enum(&value, autoplay);
        policies = web.g_object_new_with_properties(web.webkit_website_policies_get_type(), 1, key, &value);
        web.g_value_unset(&value);
        OBJECT("website-policies", webkit_website_policies_get_type, policies)
    }
    if (automation) {
        names[count] = "is-controlled-by-automation";
        web.g_value_init(&values[count], 5 << 2);
        web.g_value_set_boolean(&values[count], 1);
        count++;
    }
#undef OBJECT
    web_page *page = calloc(1, sizeof *page);
    page->view = web.g_object_new_with_properties(web.webkit_web_view_get_type(), (unsigned) count, names, values);
    for (int i = 0; i < count; i++) web.g_value_unset(&values[i]);
    if (policies != NULL) web.g_object_unref(policies);
    page->target = web.webkit_web_view_get_wpe_view(page->view);
    page->toplevel = web.wpe_display_create_toplevel(screen, 1);
    page->next = pages;
    pages = page;
    web.fotone_view_set_frame_func(page->target, (web_callback) on_frame, page, NULL);
    web.fotone_view_set_cursor_func(page->target, (web_callback) on_cursor, page);
    web.fotone_view_set_accessible_func(page->target, (web_callback) on_accessible, page, NULL);
    web.fotone_toplevel_set_fullscreen_func(page->toplevel, (web_callback) on_toplevel_fullscreen, page, NULL);
    connect_page(page);
    return NUM(page);
}

void sinty_web_page_close(uint64_t handle) {
    web_page *page = OBJ(handle);
    for (web_page **at = &pages; *at != NULL; at = &(*at)->next) {
        if (*at != page) continue;
        *at = page->next;
        break;
    }
    web.fotone_view_set_frame_func(page->target, NULL, NULL, NULL);
    web.fotone_view_set_cursor_func(page->target, NULL, NULL);
    web.fotone_view_set_accessible_func(page->target, NULL, NULL, NULL);
    web.fotone_toplevel_set_fullscreen_func(page->toplevel, NULL, NULL, NULL);
    web.g_signal_handlers_disconnect_matched(page->view, 16, 0, 0, NULL, NULL, page);
    web.g_signal_handlers_disconnect_matched(web.webkit_web_view_get_find_controller(page->view), 16, 0, 0, NULL, NULL, page);
    web.g_signal_handlers_disconnect_matched(web.webkit_web_view_get_back_forward_list(page->view), 16, 0, 0, NULL, NULL, page);
    web.wpe_view_set_toplevel(page->target, NULL);
    if (page->frame != NULL) web.g_object_unref(page->frame);
    free(page->pixels);
    if (page->certificate != NULL) web.g_object_unref(page->certificate);
    if (page->session_state != NULL) web.webkit_web_view_session_state_unref(page->session_state);
    web.g_object_unref(page->toplevel);
    web.g_object_unref(page->view);
    free(page);
}

uint64_t sinty_web_page_view(uint64_t page) {
    return NUM(((web_page *) OBJ(page))->view);
}

uint64_t sinty_web_page_part(uint64_t page, int32_t part) {
    void *view = ((web_page *) OBJ(page))->view;
    if (part == 0) return NUM(web.webkit_web_view_get_settings(view));
    if (part == 1) return NUM(web.webkit_web_view_get_user_content_manager(view));
    if (part == 2) return NUM(web.webkit_web_view_get_network_session(view));
    return NUM(web.webkit_web_view_get_context(view));
}

void sinty_web_page_map(uint64_t handle, int32_t mapped) {
    web_page *page = OBJ(handle);
    web.wpe_view_set_toplevel(page->target, mapped ? page->toplevel : NULL);
}

void sinty_web_page_show(uint64_t handle, int32_t visible) {
    web.wpe_view_set_visible(((web_page *) OBJ(handle))->target, visible);
}

void sinty_web_page_size(uint64_t handle, int32_t width, int32_t height, double scale) {
    web.fotone_toplevel_configure(((web_page *) OBJ(handle))->toplevel, width, height, scale);
}

void sinty_web_page_fullscreened(uint64_t handle, int32_t fullscreen) {
    web.fotone_toplevel_set_fullscreened(((web_page *) OBJ(handle))->toplevel, fullscreen);
}

void sinty_web_page_transparent(uint64_t handle, int32_t transparent) {
    double channel = transparent ? 0 : 1;
    double color[4] = {channel, channel, channel, channel};
    web.webkit_web_view_set_background_color(((web_page *) OBJ(handle))->view, color);
}

static void swizzle(uint32_t *to, const uint32_t *from, size_t count) {
    for (size_t i = 0; i < count; i++) {
        uint32_t pixel = from[i];
        to[i] = (pixel & 0xff00ff00u) | ((pixel & 0xffu) << 16) | ((pixel >> 16) & 0xffu);
    }
}

uint64_t sinty_web_frame(uint64_t handle, int32_t *width, int32_t *height) {
    web_page *page = OBJ(handle);
    size_t length = 0;
    if (page->frame == NULL) return 0;
    void *bytes = web.wpe_buffer_import_to_pixels(page->frame, NULL);
    if (bytes == NULL) return 0;
    int columns = web.wpe_buffer_get_width(page->frame);
    int rows = web.wpe_buffer_get_height(page->frame);
    const uint8_t *data = web.g_bytes_get_data(bytes, &length);
    size_t stride = rows > 0 ? length / (size_t) rows : 0;
    if (web_is(page->frame, web.wpe_buffer_shm_get_type())) stride = web.wpe_buffer_shm_get_stride(page->frame);
    size_t size = (size_t) columns * (size_t) rows * 4;
    if (columns <= 0 || rows <= 0 || stride < (size_t) columns * 4 || stride * (size_t) (rows - 1) + (size_t) columns * 4 > length) return 0;
    if (size != page->capacity) {
        free(page->pixels);
        page->pixels = malloc(size);
        page->capacity = page->pixels != NULL ? size : 0;
    }
    if (page->pixels == NULL) return 0;
    for (int y = 0; y < rows; y++)
        swizzle(page->pixels + (size_t) y * (size_t) columns, (const uint32_t *) (const void *) (data + (size_t) y * stride), (size_t) columns);
    *width = columns;
    *height = rows;
    return NUM(page->pixels);
}

void sinty_web_frame_shown(uint64_t handle) {
    web.fotone_view_frame_presented(((web_page *) OBJ(handle))->target);
}

const char *sinty_web_page_text(uint64_t handle, int32_t kind) {
    web_page *page = OBJ(handle);
    if (kind == 0) return web.webkit_web_view_get_uri(page->view);
    if (kind == 1) return web.webkit_web_view_get_title(page->view);
    if (kind == 2) return web.webkit_web_view_get_custom_charset(page->view);
    if (kind == 3) {
        void *resource = web.webkit_web_view_get_main_resource(page->view);
        void *response = resource != NULL ? web.webkit_web_resource_get_response(resource) : NULL;
        return response != NULL ? web.webkit_uri_response_get_mime_type(response) : NULL;
    }
    if (kind == 4) return web.fotone_view_get_accessible_plug(page->target);
    return NULL;
}

double sinty_web_page_number(uint64_t handle, int32_t kind) {
    void *view = ((web_page *) OBJ(handle))->view;
    double color[4] = {0};
    switch (kind) {
    case 0: return web.webkit_web_view_get_estimated_load_progress(view);
    case 1: return web.webkit_web_view_is_loading(view);
    case 2: return web.webkit_web_view_can_go_back(view);
    case 3: return web.webkit_web_view_can_go_forward(view);
    case 4: return web.webkit_web_view_get_zoom_level(view);
    case 5: return web.webkit_web_view_get_is_muted(view);
    case 6: return web.webkit_web_view_is_playing_audio(view);
    case 7: return web.webkit_web_view_is_editable(view);
    case 8: return web.webkit_web_view_get_is_web_process_responsive(view);
    case 9: return (double) web.webkit_web_view_get_page_id(view);
    case 10: return web.webkit_web_view_is_controlled_by_automation(view);
    case 11: return web.webkit_web_view_get_camera_capture_state(view);
    case 12: return web.webkit_web_view_get_microphone_capture_state(view);
    case 13: return web.webkit_web_view_get_display_capture_state(view);
    case 14: case 15: case 16: case 17:
        if (!web.webkit_web_view_get_theme_color(view, color)) return -1;
        return color[kind - 14];
    default: return 0;
    }
}

void sinty_web_page_set(uint64_t handle, int32_t kind, double value) {
    void *view = ((web_page *) OBJ(handle))->view;
    if (kind == 4) web.webkit_web_view_set_zoom_level(view, value);
    if (kind == 5) web.webkit_web_view_set_is_muted(view, value != 0);
    if (kind == 7) web.webkit_web_view_set_editable(view, value != 0);
    if (kind == 11) web.webkit_web_view_set_camera_capture_state(view, (int) value);
    if (kind == 12) web.webkit_web_view_set_microphone_capture_state(view, (int) value);
    if (kind == 13) web.webkit_web_view_set_display_capture_state(view, (int) value);
}

void sinty_web_page_go(uint64_t handle, int32_t kind) {
    void *view = ((web_page *) OBJ(handle))->view;
    if (kind == 0) web.webkit_web_view_reload(view);
    if (kind == 1) web.webkit_web_view_reload_bypass_cache(view);
    if (kind == 2) web.webkit_web_view_stop_loading(view);
    if (kind == 3) web.webkit_web_view_go_back(view);
    if (kind == 4) web.webkit_web_view_go_forward(view);
    if (kind == 5) web.webkit_web_view_try_close(view);
    if (kind == 6) web.webkit_web_view_terminate_web_process(view);
    if (kind == 7) web.webkit_web_view_toggle_inspector(view);
}

void sinty_web_page_load(uint64_t handle, const char *uri) {
    web.webkit_web_view_load_uri(((web_page *) OBJ(handle))->view, uri);
}

void sinty_web_page_load_html(uint64_t handle, const char *html, const char *base) {
    web.webkit_web_view_load_html(((web_page *) OBJ(handle))->view, html, base);
}

void sinty_web_page_load_alternate(uint64_t handle, const char *html, const char *uri, const char *base) {
    web.webkit_web_view_load_alternate_html(((web_page *) OBJ(handle))->view, html, uri, base);
}

void sinty_web_page_load_bytes(uint64_t handle, const uint8_t *data, uint64_t size, const char *mime, const char *encoding, const char *base) {
    void *bytes = web.g_bytes_new(data, size);
    web.webkit_web_view_load_bytes(((web_page *) OBJ(handle))->view, bytes, mime, encoding, base);
    web.g_bytes_unref(bytes);
}

void sinty_web_page_command(uint64_t handle, const char *command, const char *argument) {
    void *view = ((web_page *) OBJ(handle))->view;
    if (argument != NULL) web.webkit_web_view_execute_editing_command_with_argument(view, command, argument);
    else web.webkit_web_view_execute_editing_command(view, command);
}

char *sinty_web_page_history(uint64_t handle, int32_t offset) {
    void *list = web.webkit_web_view_get_back_forward_list(((web_page *) OBJ(handle))->view);
    void *item = web.webkit_back_forward_list_get_nth_item(list, offset);
    if (item == NULL) return NULL;
    const char *title = web.webkit_back_forward_list_item_get_title(item);
    return web.g_strconcat(web.webkit_back_forward_list_item_get_uri(item), "\n", title != NULL ? title : "", NULL);
}

void sinty_web_page_history_go(uint64_t handle, int32_t offset) {
    void *view = ((web_page *) OBJ(handle))->view;
    void *item = web.webkit_back_forward_list_get_nth_item(web.webkit_web_view_get_back_forward_list(view), offset);
    if (item != NULL) web.webkit_web_view_go_to_back_forward_list_item(view, item);
}

char *sinty_web_page_tls(uint64_t handle, int32_t *errors) {
    void *certificate = NULL;
    char *pem = NULL;
    *errors = 0;
    if (!web.webkit_web_view_get_tls_info(((web_page *) OBJ(handle))->view, &certificate, errors) || certificate == NULL) return NULL;
    web.g_object_get(certificate, "certificate-pem", &pem, NULL);
    return pem;
}

void sinty_web_page_allow_certificate(uint64_t handle, const char *host) {
    web_page *page = OBJ(handle);
    if (page->certificate == NULL) return;
    web.webkit_network_session_allow_tls_certificate_for_host(web.webkit_web_view_get_network_session(page->view), page->certificate, host);
}

void sinty_web_find(uint64_t handle, int32_t kind, const char *text, uint32_t options, uint32_t limit) {
    void *finder = web.webkit_web_view_get_find_controller(((web_page *) OBJ(handle))->view);
    if (kind == 0) web.webkit_find_controller_search_finish(finder);
    if (kind == 1) web.webkit_find_controller_search(finder, text, options, limit);
    if (kind == 2) web.webkit_find_controller_search_next(finder);
    if (kind == 3) web.webkit_find_controller_search_previous(finder);
    if (kind == 4) web.webkit_find_controller_count_matches(finder, text, options, limit);
}

void sinty_web_page_suspend(uint64_t handle, int32_t suspended) {
    web_page *page = OBJ(handle);
    if (page->frozen == suspended) return;
    page->frozen = suspended;
    web.webkit_fotone_web_view_set_suspended(page->view, suspended);
}

void sinty_web_page_sleep(uint64_t handle) {
    web_page *page = OBJ(handle);
    if (page->session_state != NULL) return;
    page->session_state = web.webkit_web_view_get_session_state(page->view);
    web.webkit_web_view_load_uri(page->view, "about:blank");
}

int32_t sinty_web_page_wake(uint64_t handle) {
    web_page *page = OBJ(handle);
    if (page->session_state == NULL) return 0;
    web.webkit_web_view_restore_session_state(page->view, page->session_state);
    web.webkit_web_view_session_state_unref(page->session_state);
    page->session_state = NULL;
    void *list = web.webkit_web_view_get_back_forward_list(page->view);
    void *item = web.webkit_back_forward_list_get_nth_item(list, 0);
    if (item != NULL) web.webkit_web_view_go_to_back_forward_list_item(page->view, item);
    return 1;
}

uint8_t *sinty_web_page_state(uint64_t handle, uint64_t *size) {
    void *state = web.webkit_web_view_get_session_state(((web_page *) OBJ(handle))->view);
    void *bytes = web.webkit_web_view_session_state_serialize(state);
    size_t length = 0;
    const void *data = web.g_bytes_get_data(bytes, &length);
    uint8_t *copy = web.g_malloc(length + 1);
    memcpy(copy, data, length);
    *size = length;
    web.g_bytes_unref(bytes);
    web.webkit_web_view_session_state_unref(state);
    return copy;
}

int32_t sinty_web_page_restore(uint64_t handle, const uint8_t *data, uint64_t size) {
    void *bytes = web.g_bytes_new(data, size);
    void *state = web.webkit_web_view_session_state_new(bytes);
    web.g_bytes_unref(bytes);
    if (state == NULL) return 0;
    web.webkit_web_view_restore_session_state(((web_page *) OBJ(handle))->view, state);
    web.webkit_web_view_session_state_unref(state);
    return 1;
}
