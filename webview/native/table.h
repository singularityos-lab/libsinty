#ifndef SINTY_WEB_TABLE_H
#define SINTY_WEB_TABLE_H

#define WEB_TABLE \
    WEB_FN(void *, FcFontList, (void *, void *, void *)) \
    WEB_FN(void, FcFontSetDestroy, (void *)) \
    WEB_FN(int, FcObjectSetAdd, (void *, const char *)) \
    WEB_FN(void *, FcObjectSetCreate, (void)) \
    WEB_FN(void, FcObjectSetDestroy, (void *)) \
    WEB_FN(void *, FcPatternCreate, (void)) \
    WEB_FN(void, FcPatternDestroy, (void *)) \
    WEB_FN(int, FcPatternGetString, (void *, const char *, int, unsigned char **)) \
    WEB_FN(void, fotone_display_add_format, (void *, uint32_t, uint64_t)) \
    WEB_FN(void *, fotone_display_new, (const char *)) \
    WEB_FN(void, fotone_display_set_input_method_func, (void *, web_callback, void *)) \
    WEB_FN(void, fotone_display_set_output, (void *, const char *, int)) \
    WEB_FN(void, fotone_display_set_screen, (void *, int, int, double)) \
    WEB_FN(void, fotone_toplevel_configure, (void *, int, int, double)) \
    WEB_FN(void, fotone_toplevel_set_fullscreen_func, (void *, web_callback, void *, web_callback)) \
    WEB_FN(void, fotone_toplevel_set_fullscreened, (void *, int)) \
    WEB_FN(void, fotone_view_frame_presented, (void *)) \
    WEB_FN(const char *, fotone_view_get_accessible_plug, (void *)) \
    WEB_FN(void, fotone_view_set_accessible_func, (void *, web_callback, void *, web_callback)) \
    WEB_FN(void, fotone_view_set_cursor_func, (void *, web_callback, void *)) \
    WEB_FN(void, fotone_view_set_frame_func, (void *, web_callback, void *, web_callback)) \
    WEB_FN(void *, jsc_context_evaluate, (void *, const char *, ptrdiff_t)) \
    WEB_FN(void *, jsc_value_get_context, (void *)) \
    WEB_FN(int, jsc_value_is_array, (void *)) \
    WEB_FN(int, jsc_value_is_boolean, (void *)) \
    WEB_FN(int, jsc_value_is_function, (void *)) \
    WEB_FN(int, jsc_value_is_null, (void *)) \
    WEB_FN(int, jsc_value_is_number, (void *)) \
    WEB_FN(int, jsc_value_is_object, (void *)) \
    WEB_FN(int, jsc_value_is_string, (void *)) \
    WEB_FN(void *, jsc_value_new_from_json, (void *, const char *)) \
    WEB_FN(void *, jsc_value_new_undefined, (void *)) \
    WEB_FN(int, jsc_value_to_boolean, (void *)) \
    WEB_FN(double, jsc_value_to_double, (void *)) \
    WEB_FN(char *, jsc_value_to_json, (void *, unsigned)) \
    WEB_FN(char *, jsc_value_to_string, (void *)) \
    WEB_FN(void *, webkit_application_info_new, (void)) \
    WEB_FN(void, webkit_application_info_set_name, (void *, const char *)) \
    WEB_FN(void, webkit_application_info_set_version, (void *, uint64_t, uint64_t, uint64_t)) \
    WEB_FN(void, webkit_application_info_unref, (void *)) \
    WEB_FN(void, webkit_authentication_request_authenticate, (void *, void *)) \
    WEB_FN(void, webkit_authentication_request_cancel, (void *)) \
    WEB_FN(const char *, webkit_authentication_request_get_host, (void *)) \
    WEB_FN(unsigned, webkit_authentication_request_get_port, (void *)) \
    WEB_FN(void *, webkit_authentication_request_get_proposed_credential, (void *)) \
    WEB_FN(const char *, webkit_authentication_request_get_realm, (void *)) \
    WEB_FN(int, webkit_authentication_request_get_scheme, (void *)) \
    WEB_FN(int, webkit_authentication_request_is_for_proxy, (void *)) \
    WEB_FN(int, webkit_authentication_request_is_retry, (void *)) \
    WEB_FN(const char *, webkit_automation_session_get_id, (void *)) \
    WEB_FN(void, webkit_automation_session_set_application_info, (void *, void *)) \
    WEB_FN(size_t, webkit_autoplay_policy_get_type, (void)) \
    WEB_FN(void *, webkit_back_forward_list_get_nth_item, (void *, int)) \
    WEB_FN(const char *, webkit_back_forward_list_item_get_title, (void *)) \
    WEB_FN(const char *, webkit_back_forward_list_item_get_uri, (void *)) \
    WEB_FN(void *, webkit_context_menu_get_item_at_position, (void *, unsigned)) \
    WEB_FN(unsigned, webkit_context_menu_get_n_items, (void *)) \
    WEB_FN(int, webkit_context_menu_get_position, (void *, int *, int *)) \
    WEB_FN(void *, webkit_context_menu_item_get_gaction, (void *)) \
    WEB_FN(void *, webkit_context_menu_item_get_gaction_target, (void *)) \
    WEB_FN(int, webkit_context_menu_item_get_stock_action, (void *)) \
    WEB_FN(void *, webkit_context_menu_item_get_submenu, (void *)) \
    WEB_FN(const char *, webkit_context_menu_item_get_title, (void *)) \
    WEB_FN(int, webkit_context_menu_item_is_separator, (void *)) \
    WEB_FN(void, webkit_cookie_manager_set_accept_policy, (void *, int)) \
    WEB_FN(void, webkit_cookie_manager_set_persistent_storage, (void *, const char *, int)) \
    WEB_FN(void, webkit_credential_free, (void *)) \
    WEB_FN(const char *, webkit_credential_get_username, (void *)) \
    WEB_FN(void *, webkit_credential_new, (const char *, const char *, int)) \
    WEB_FN(size_t, webkit_device_info_permission_request_get_type, (void)) \
    WEB_FN(void, webkit_download_cancel, (void *)) \
    WEB_FN(const char *, webkit_download_get_destination, (void *)) \
    WEB_FN(double, webkit_download_get_elapsed_time, (void *)) \
    WEB_FN(double, webkit_download_get_estimated_progress, (void *)) \
    WEB_FN(uint64_t, webkit_download_get_received_data_length, (void *)) \
    WEB_FN(void *, webkit_download_get_request, (void *)) \
    WEB_FN(void *, webkit_download_get_response, (void *)) \
    WEB_FN(void *, webkit_download_get_web_view, (void *)) \
    WEB_FN(void, webkit_download_set_allow_overwrite, (void *, int)) \
    WEB_FN(void, webkit_download_set_destination, (void *, const char *)) \
    WEB_FN(void, webkit_favicon_database_get_page_icons, (void *, const char *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_favicon_database_get_page_icons_finish, (void *, void *, web_error **)) \
    WEB_FN(const char *, webkit_feature_get_identifier, (void *)) \
    WEB_FN(void *, webkit_feature_list_get, (void *, size_t)) \
    WEB_FN(size_t, webkit_feature_list_get_length, (void *)) \
    WEB_FN(void, webkit_feature_list_unref, (void *)) \
    WEB_FN(void, webkit_file_chooser_request_cancel, (void *)) \
    WEB_FN(const char *const *, webkit_file_chooser_request_get_mime_types, (void *)) \
    WEB_FN(int, webkit_file_chooser_request_get_select_multiple, (void *)) \
    WEB_FN(const char *const *, webkit_file_chooser_request_get_selected_files, (void *)) \
    WEB_FN(void, webkit_file_chooser_request_select_files, (void *, const char *const *)) \
    WEB_FN(void, webkit_find_controller_count_matches, (void *, const char *, uint32_t, unsigned)) \
    WEB_FN(void, webkit_find_controller_search, (void *, const char *, uint32_t, unsigned)) \
    WEB_FN(void, webkit_find_controller_search_finish, (void *)) \
    WEB_FN(void, webkit_find_controller_search_next, (void *)) \
    WEB_FN(void, webkit_find_controller_search_previous, (void *)) \
    WEB_FN(size_t, webkit_geolocation_permission_request_get_type, (void)) \
    WEB_FN(int, webkit_hit_test_result_context_is_image, (void *)) \
    WEB_FN(int, webkit_hit_test_result_context_is_link, (void *)) \
    WEB_FN(int, webkit_hit_test_result_context_is_media, (void *)) \
    WEB_FN(unsigned, webkit_hit_test_result_get_context, (void *)) \
    WEB_FN(const char *, webkit_hit_test_result_get_image_uri, (void *)) \
    WEB_FN(const char *, webkit_hit_test_result_get_link_label, (void *)) \
    WEB_FN(const char *, webkit_hit_test_result_get_link_uri, (void *)) \
    WEB_FN(const char *, webkit_hit_test_result_get_media_uri, (void *)) \
    WEB_FN(void *, webkit_image_as_bytes, (void *)) \
    WEB_FN(int, webkit_image_get_height, (void *)) \
    WEB_FN(unsigned, webkit_image_get_stride, (void *)) \
    WEB_FN(int, webkit_image_get_width, (void *)) \
    WEB_FN(void *, webkit_image_list_get, (void *, size_t)) \
    WEB_FN(size_t, webkit_image_list_get_length, (void *)) \
    WEB_FN(void, webkit_image_list_unref, (void *)) \
    WEB_FN(size_t, webkit_media_key_system_permission_request_get_type, (void)) \
    WEB_FN(void, webkit_memory_pressure_settings_free, (void *)) \
    WEB_FN(void *, webkit_memory_pressure_settings_new, (void)) \
    WEB_FN(void, webkit_memory_pressure_settings_set_conservative_threshold, (void *, double)) \
    WEB_FN(void, webkit_memory_pressure_settings_set_kill_threshold, (void *, double)) \
    WEB_FN(void, webkit_memory_pressure_settings_set_memory_limit, (void *, unsigned)) \
    WEB_FN(void, webkit_memory_pressure_settings_set_poll_interval, (void *, double)) \
    WEB_FN(void, webkit_memory_pressure_settings_set_strict_threshold, (void *, double)) \
    WEB_FN(const char *, webkit_navigation_action_get_frame_name, (void *)) \
    WEB_FN(unsigned, webkit_navigation_action_get_modifiers, (void *)) \
    WEB_FN(unsigned, webkit_navigation_action_get_mouse_button, (void *)) \
    WEB_FN(int, webkit_navigation_action_get_navigation_type, (void *)) \
    WEB_FN(void *, webkit_navigation_action_get_request, (void *)) \
    WEB_FN(int, webkit_navigation_action_is_redirect, (void *)) \
    WEB_FN(int, webkit_navigation_action_is_user_gesture, (void *)) \
    WEB_FN(void *, webkit_navigation_policy_decision_get_navigation_action, (void *)) \
    WEB_FN(void, webkit_network_proxy_settings_free, (void *)) \
    WEB_FN(void *, webkit_network_proxy_settings_new, (const char *, const char *const *)) \
    WEB_FN(void, webkit_network_session_allow_tls_certificate_for_host, (void *, void *, const char *)) \
    WEB_FN(void *, webkit_network_session_download_uri, (void *, const char *)) \
    WEB_FN(void *, webkit_network_session_get_cookie_manager, (void *)) \
    WEB_FN(void *, webkit_network_session_get_default, (void)) \
    WEB_FN(size_t, webkit_network_session_get_type, (void)) \
    WEB_FN(void *, webkit_network_session_get_website_data_manager, (void *)) \
    WEB_FN(int, webkit_network_session_is_ephemeral, (void *)) \
    WEB_FN(void *, webkit_network_session_new, (const char *, const char *)) \
    WEB_FN(void *, webkit_network_session_new_ephemeral, (void)) \
    WEB_FN(void, webkit_network_session_set_itp_enabled, (void *, int)) \
    WEB_FN(void, webkit_network_session_set_memory_pressure_settings, (void *)) \
    WEB_FN(void, webkit_network_session_set_persistent_credential_storage_enabled, (void *, int)) \
    WEB_FN(void, webkit_network_session_set_proxy_settings, (void *, int, void *)) \
    WEB_FN(void, webkit_network_session_set_tls_errors_policy, (void *, int)) \
    WEB_FN(void, webkit_notification_clicked, (void *)) \
    WEB_FN(void, webkit_notification_close, (void *)) \
    WEB_FN(const char *, webkit_notification_get_body, (void *)) \
    WEB_FN(uint64_t, webkit_notification_get_id, (void *)) \
    WEB_FN(const char *, webkit_notification_get_tag, (void *)) \
    WEB_FN(const char *, webkit_notification_get_title, (void *)) \
    WEB_FN(size_t, webkit_notification_permission_request_get_type, (void)) \
    WEB_FN(void, webkit_option_menu_activate_item, (void *, unsigned)) \
    WEB_FN(void, webkit_option_menu_close, (void *)) \
    WEB_FN(void *, webkit_option_menu_get_item, (void *, unsigned)) \
    WEB_FN(unsigned, webkit_option_menu_get_n_items, (void *)) \
    WEB_FN(const char *, webkit_option_menu_item_get_label, (void *)) \
    WEB_FN(const char *, webkit_option_menu_item_get_tooltip, (void *)) \
    WEB_FN(int, webkit_option_menu_item_is_enabled, (void *)) \
    WEB_FN(int, webkit_option_menu_item_is_group_child, (void *)) \
    WEB_FN(int, webkit_option_menu_item_is_group_label, (void *)) \
    WEB_FN(int, webkit_option_menu_item_is_selected, (void *)) \
    WEB_FN(void, webkit_permission_request_allow, (void *)) \
    WEB_FN(void, webkit_permission_request_deny, (void *)) \
    WEB_FN(size_t, webkit_pointer_lock_permission_request_get_type, (void)) \
    WEB_FN(void, webkit_policy_decision_download, (void *)) \
    WEB_FN(void, webkit_policy_decision_ignore, (void *)) \
    WEB_FN(void, webkit_policy_decision_use, (void *)) \
    WEB_FN(void, webkit_policy_decision_use_with_policies, (void *, void *)) \
    WEB_FN(void *, webkit_response_policy_decision_get_request, (void *)) \
    WEB_FN(void *, webkit_response_policy_decision_get_response, (void *)) \
    WEB_FN(int, webkit_response_policy_decision_is_main_frame_main_resource, (void *)) \
    WEB_FN(int, webkit_response_policy_decision_is_mime_type_supported, (void *)) \
    WEB_FN(void, webkit_script_dialog_close, (void *)) \
    WEB_FN(void, webkit_script_dialog_confirm_set_confirmed, (void *, int)) \
    WEB_FN(int, webkit_form_submission_request_list_text_fields, (void *, web_array **, web_array **)) \
    WEB_FN(int, webkit_script_dialog_get_dialog_type, (void *)) \
    WEB_FN(const char *, webkit_script_dialog_get_message, (void *)) \
    WEB_FN(const char *, webkit_script_dialog_prompt_get_default_text, (void *)) \
    WEB_FN(void, webkit_script_dialog_prompt_set_text, (void *, const char *)) \
    WEB_FN(void *, webkit_script_dialog_ref, (void *)) \
    WEB_FN(void, webkit_script_dialog_unref, (void *)) \
    WEB_FN(void *, webkit_script_message_reply_ref, (void *)) \
    WEB_FN(void, webkit_script_message_reply_return_error_message, (void *, const char *)) \
    WEB_FN(void, webkit_script_message_reply_return_value, (void *, void *)) \
    WEB_FN(void, webkit_script_message_reply_unref, (void *)) \
    WEB_FN(void, webkit_security_manager_register_uri_scheme_as_cors_enabled, (void *, const char *)) \
    WEB_FN(void, webkit_security_manager_register_uri_scheme_as_secure, (void *, const char *)) \
    WEB_FN(void *, webkit_security_origin_new_for_uri, (const char *)) \
    WEB_FN(void, webkit_security_origin_unref, (void *)) \
    WEB_FN(void *, webkit_settings_get_all_features, (void)) \
    WEB_FN(size_t, webkit_settings_get_type, (void)) \
    WEB_FN(void *, webkit_settings_new, (void)) \
    WEB_FN(void, webkit_settings_set_feature_enabled, (void *, void *, int)) \
    WEB_FN(void, webkit_settings_set_user_agent, (void *, const char *)) \
    WEB_FN(void, webkit_settings_set_user_agent_with_application_details, (void *, const char *, const char *)) \
    WEB_FN(const char *, webkit_uri_request_get_http_method, (void *)) \
    WEB_FN(const char *, webkit_uri_request_get_uri, (void *)) \
    WEB_FN(uint64_t, webkit_uri_response_get_content_length, (void *)) \
    WEB_FN(const char *, webkit_uri_response_get_mime_type, (void *)) \
    WEB_FN(unsigned, webkit_uri_response_get_status_code, (void *)) \
    WEB_FN(const char *, webkit_uri_response_get_suggested_filename, (void *)) \
    WEB_FN(void, webkit_uri_scheme_request_finish_error, (void *, web_error *)) \
    WEB_FN(void, webkit_uri_scheme_request_finish_with_response, (void *, void *)) \
    WEB_FN(const char *, webkit_uri_scheme_request_get_http_method, (void *)) \
    WEB_FN(const char *, webkit_uri_scheme_request_get_path, (void *)) \
    WEB_FN(const char *, webkit_uri_scheme_request_get_uri, (void *)) \
    WEB_FN(void *, webkit_uri_scheme_request_get_web_view, (void *)) \
    WEB_FN(void *, webkit_uri_scheme_response_new, (void *, int64_t)) \
    WEB_FN(void, webkit_uri_scheme_response_set_content_type, (void *, const char *)) \
    WEB_FN(void, webkit_uri_scheme_response_set_http_headers, (void *, void *)) \
    WEB_FN(void, webkit_uri_scheme_response_set_status, (void *, unsigned, const char *)) \
    WEB_FN(void, webkit_user_content_filter_store_fetch_identifiers, (void *, void *, web_callback, void *)) \
    WEB_FN(char **, webkit_user_content_filter_store_fetch_identifiers_finish, (void *, void *)) \
    WEB_FN(void, webkit_user_content_filter_store_load, (void *, const char *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_user_content_filter_store_load_finish, (void *, void *, web_error **)) \
    WEB_FN(void *, webkit_user_content_filter_store_new, (const char *)) \
    WEB_FN(void, webkit_user_content_filter_store_remove, (void *, const char *, void *, web_callback, void *)) \
    WEB_FN(int, webkit_user_content_filter_store_remove_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_user_content_filter_store_save, (void *, const char *, void *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_user_content_filter_store_save_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_user_content_filter_unref, (void *)) \
    WEB_FN(void, webkit_user_content_manager_add_filter, (void *, void *)) \
    WEB_FN(void, webkit_user_content_manager_add_script, (void *, void *)) \
    WEB_FN(void, webkit_user_content_manager_add_style_sheet, (void *, void *)) \
    WEB_FN(size_t, webkit_user_content_manager_get_type, (void)) \
    WEB_FN(void *, webkit_user_content_manager_new, (void)) \
    WEB_FN(int, webkit_user_content_manager_register_script_message_handler, (void *, const char *, const char *)) \
    WEB_FN(int, webkit_user_content_manager_register_script_message_handler_with_reply, (void *, const char *, const char *)) \
    WEB_FN(void, webkit_user_content_manager_remove_all_filters, (void *)) \
    WEB_FN(void, webkit_user_content_manager_remove_all_scripts, (void *)) \
    WEB_FN(void, webkit_user_content_manager_remove_all_style_sheets, (void *)) \
    WEB_FN(void, webkit_user_content_manager_remove_filter, (void *, void *)) \
    WEB_FN(void, webkit_user_content_manager_remove_filter_by_id, (void *, const char *)) \
    WEB_FN(void, webkit_user_content_manager_remove_script, (void *, void *)) \
    WEB_FN(void, webkit_user_content_manager_remove_style_sheet, (void *, void *)) \
    WEB_FN(void, webkit_user_content_manager_unregister_script_message_handler, (void *, const char *, const char *)) \
    WEB_FN(int, webkit_user_media_permission_is_for_audio_device, (void *)) \
    WEB_FN(int, webkit_user_media_permission_is_for_display_device, (void *)) \
    WEB_FN(int, webkit_user_media_permission_is_for_video_device, (void *)) \
    WEB_FN(size_t, webkit_user_media_permission_request_get_type, (void)) \
    WEB_FN(void *, webkit_user_script_new, (const char *, int, int, const char *const *, const char *const *)) \
    WEB_FN(void *, webkit_user_script_new_for_world, (const char *, int, int, const char *, const char *const *, const char *const *)) \
    WEB_FN(void *, webkit_user_script_ref, (void *)) \
    WEB_FN(void, webkit_user_script_unref, (void *)) \
    WEB_FN(void *, webkit_user_style_sheet_new, (const char *, int, int, const char *const *, const char *const *)) \
    WEB_FN(void *, webkit_user_style_sheet_new_for_world, (const char *, int, int, const char *, const char *const *, const char *const *)) \
    WEB_FN(void *, webkit_user_style_sheet_ref, (void *)) \
    WEB_FN(void, webkit_user_style_sheet_unref, (void *)) \
    WEB_FN(void *, webkit_web_context_get_default, (void)) \
    WEB_FN(void *, webkit_web_context_get_security_manager, (void *)) \
    WEB_FN(size_t, webkit_web_context_get_type, (void)) \
    WEB_FN(void, webkit_web_context_initialize_notification_permissions, (void *, void *, void *)) \
    WEB_FN(void, webkit_web_context_register_uri_scheme, (void *, const char *, web_callback, void *, web_callback)) \
    WEB_FN(void *, webkit_web_context_get_network_session_for_automation, (void *)) \
    WEB_FN(void, webkit_web_context_set_automation_allowed, (void *, int)) \
    WEB_FN(void, webkit_web_context_set_cache_model, (void *, int)) \
    WEB_FN(void, webkit_web_context_set_preferred_languages, (void *, const char *const *)) \
    WEB_FN(void, webkit_web_context_set_spell_checking_enabled, (void *, int)) \
    WEB_FN(void, webkit_web_context_set_spell_checking_languages, (void *, const char *const *)) \
    WEB_FN(void, webkit_web_resource_get_data, (void *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_web_resource_get_data_finish, (void *, void *, size_t *, web_error **)) \
    WEB_FN(void *, webkit_web_resource_get_response, (void *)) \
    WEB_FN(const char *, webkit_web_resource_get_uri, (void *)) \
    WEB_FN(void, webkit_web_view_call_async_javascript_function, (void *, const char *, ptrdiff_t, void *, const char *, const char *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_web_view_call_async_javascript_function_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_web_view_can_execute_editing_command, (void *, const char *, void *, web_callback, void *)) \
    WEB_FN(int, webkit_web_view_can_execute_editing_command_finish, (void *, void *, web_error **)) \
    WEB_FN(int, webkit_web_view_can_go_back, (void *)) \
    WEB_FN(int, webkit_web_view_can_go_forward, (void *)) \
    WEB_FN(void *, webkit_web_view_download_uri, (void *, const char *)) \
    WEB_FN(void, webkit_web_view_evaluate_javascript, (void *, const char *, ptrdiff_t, const char *, const char *, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_web_view_evaluate_javascript_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_web_view_execute_editing_command, (void *, const char *)) \
    WEB_FN(void, webkit_web_view_execute_editing_command_with_argument, (void *, const char *, const char *)) \
    WEB_FN(void *, webkit_web_view_get_back_forward_list, (void *)) \
    WEB_FN(int, webkit_web_view_get_camera_capture_state, (void *)) \
    WEB_FN(void *, webkit_web_view_get_context, (void *)) \
    WEB_FN(const char *, webkit_web_view_get_custom_charset, (void *)) \
    WEB_FN(int, webkit_web_view_get_display_capture_state, (void *)) \
    WEB_FN(double, webkit_web_view_get_estimated_load_progress, (void *)) \
    WEB_FN(void *, webkit_web_view_get_find_controller, (void *)) \
    WEB_FN(int, webkit_web_view_get_is_muted, (void *)) \
    WEB_FN(int, webkit_web_view_get_is_web_process_responsive, (void *)) \
    WEB_FN(void *, webkit_web_view_get_main_resource, (void *)) \
    WEB_FN(int, webkit_web_view_get_microphone_capture_state, (void *)) \
    WEB_FN(void *, webkit_web_view_get_network_session, (void *)) \
    WEB_FN(void *, webkit_web_view_get_page_icons, (void *)) \
    WEB_FN(uint64_t, webkit_web_view_get_page_id, (void *)) \
    WEB_FN(void *, webkit_web_view_get_session_state, (void *)) \
    WEB_FN(void *, webkit_web_view_get_settings, (void *)) \
    WEB_FN(void, webkit_web_view_get_snapshot, (void *, int, int, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_web_view_get_snapshot_finish, (void *, void *, web_error **)) \
    WEB_FN(int, webkit_web_view_get_theme_color, (void *, void *)) \
    WEB_FN(const char *, webkit_web_view_get_title, (void *)) \
    WEB_FN(int, webkit_web_view_get_tls_info, (void *, void **, void *)) \
    WEB_FN(size_t, webkit_web_view_get_type, (void)) \
    WEB_FN(const char *, webkit_web_view_get_uri, (void *)) \
    WEB_FN(void *, webkit_web_view_get_user_content_manager, (void *)) \
    WEB_FN(void *, webkit_web_view_get_wpe_view, (void *)) \
    WEB_FN(double, webkit_web_view_get_zoom_level, (void *)) \
    WEB_FN(void, webkit_web_view_go_back, (void *)) \
    WEB_FN(void, webkit_web_view_go_forward, (void *)) \
    WEB_FN(void, webkit_web_view_go_to_back_forward_list_item, (void *, void *)) \
    WEB_FN(int, webkit_web_view_is_controlled_by_automation, (void *)) \
    WEB_FN(int, webkit_web_view_is_editable, (void *)) \
    WEB_FN(int, webkit_web_view_is_loading, (void *)) \
    WEB_FN(int, webkit_web_view_is_playing_audio, (void *)) \
    WEB_FN(void, webkit_web_view_load_alternate_html, (void *, const char *, const char *, const char *)) \
    WEB_FN(void, webkit_web_view_load_bytes, (void *, void *, const char *, const char *, const char *)) \
    WEB_FN(void, webkit_web_view_load_html, (void *, const char *, const char *)) \
    WEB_FN(void, webkit_web_view_load_request, (void *, void *)) \
    WEB_FN(void, webkit_web_view_load_uri, (void *, const char *)) \
    WEB_FN(void, webkit_web_view_reload, (void *)) \
    WEB_FN(void, webkit_web_view_reload_bypass_cache, (void *)) \
    WEB_FN(void, webkit_web_view_restore_session_state, (void *, void *)) \
    WEB_FN(void, webkit_web_view_save_to_file, (void *, void *, int, void *, web_callback, void *)) \
    WEB_FN(int, webkit_web_view_save_to_file_finish, (void *, void *, web_error **)) \
    WEB_FN(void *, webkit_web_view_session_state_new, (void *)) \
    WEB_FN(void *, webkit_web_view_session_state_serialize, (void *)) \
    WEB_FN(void, webkit_web_view_session_state_unref, (void *)) \
    WEB_FN(void, webkit_web_view_set_background_color, (void *, void *)) \
    WEB_FN(void, webkit_web_view_set_camera_capture_state, (void *, int)) \
    WEB_FN(void, webkit_web_view_set_display_capture_state, (void *, int)) \
    WEB_FN(void, webkit_web_view_set_editable, (void *, int)) \
    WEB_FN(void, webkit_web_view_set_is_muted, (void *, int)) \
    WEB_FN(void, webkit_web_view_set_microphone_capture_state, (void *, int)) \
    WEB_FN(void, webkit_web_view_set_settings, (void *, void *)) \
    WEB_FN(void, webkit_web_view_set_zoom_level, (void *, double)) \
    WEB_FN(void, webkit_web_view_stop_loading, (void *)) \
    WEB_FN(void, webkit_web_view_terminate_web_process, (void *)) \
    WEB_FN(void, webkit_web_view_toggle_inspector, (void *)) \
    WEB_FN(void, webkit_web_view_try_close, (void *)) \
    WEB_FN(const char *, webkit_website_data_access_permission_request_get_current_domain, (void *)) \
    WEB_FN(const char *, webkit_website_data_access_permission_request_get_requesting_domain, (void *)) \
    WEB_FN(size_t, webkit_website_data_access_permission_request_get_type, (void)) \
    WEB_FN(const char *, webkit_website_data_get_name, (void *)) \
    WEB_FN(uint64_t, webkit_website_data_get_size, (void *, int)) \
    WEB_FN(int, webkit_website_data_get_types, (void *)) \
    WEB_FN(void, webkit_website_data_manager_clear, (void *, int, int64_t, void *, web_callback, void *)) \
    WEB_FN(int, webkit_website_data_manager_clear_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_website_data_manager_fetch, (void *, int, void *, web_callback, void *)) \
    WEB_FN(void *, webkit_website_data_manager_fetch_finish, (void *, void *, web_error **)) \
    WEB_FN(void *, webkit_website_data_manager_get_favicon_database, (void *)) \
    WEB_FN(void, webkit_website_data_manager_remove, (void *, int, void *, void *, web_callback, void *)) \
    WEB_FN(int, webkit_website_data_manager_remove_finish, (void *, void *, web_error **)) \
    WEB_FN(void, webkit_website_data_manager_set_favicons_enabled, (void *, int)) \
    WEB_FN(void, webkit_website_data_unref, (void *)) \
    WEB_FN(size_t, webkit_website_policies_get_type, (void)) \
    WEB_FN(int, wpe_buffer_get_height, (void *)) \
    WEB_FN(int, wpe_buffer_get_width, (void *)) \
    WEB_FN(void *, wpe_buffer_import_to_pixels, (void *, web_error **)) \
    WEB_FN(unsigned, wpe_buffer_shm_get_stride, (void *)) \
    WEB_FN(size_t, wpe_buffer_shm_get_type, (void)) \
    WEB_FN(int, wpe_display_connect, (void *, web_error **)) \
    WEB_FN(void *, wpe_display_create_toplevel, (void *, unsigned)) \
    WEB_FN(void *, wpe_display_get_settings, (void *)) \
    WEB_FN(size_t, wpe_display_get_type, (void)) \
    WEB_FN(void *, wpe_event_keyboard_new, (int, void *, int, uint32_t, int, unsigned, unsigned)) \
    WEB_FN(void *, wpe_event_pointer_button_new, (int, void *, int, uint32_t, int, unsigned, double, double, unsigned)) \
    WEB_FN(void *, wpe_event_pointer_move_new, (int, void *, int, uint32_t, int, double, double, double, double)) \
    WEB_FN(void *, wpe_event_scroll_new, (void *, int, uint32_t, int, double, double, int, int, double, double)) \
    WEB_FN(void *, wpe_event_touch_new, (int, void *, int, uint32_t, int, uint32_t, double, double)) \
    WEB_FN(void, wpe_event_unref, (void *)) \
    WEB_FN(int, wpe_input_method_context_get_input_hints, (void *)) \
    WEB_FN(int, wpe_input_method_context_get_input_purpose, (void *)) \
    WEB_FN(size_t, wpe_input_method_context_get_type, (void)) \
    WEB_FN(void *, wpe_input_method_context_get_view, (void *)) \
    WEB_FN(void *, wpe_input_method_underline_new, (unsigned, unsigned)) \
    WEB_FN(int, wpe_settings_set_boolean, (void *, const char *, int, int, web_error **)) \
    WEB_FN(int, wpe_settings_set_byte, (void *, const char *, uint8_t, int, web_error **)) \
    WEB_FN(int, wpe_settings_set_double, (void *, const char *, double, int, web_error **)) \
    WEB_FN(int, wpe_settings_set_string, (void *, const char *, const char *, int, web_error **)) \
    WEB_FN(int, wpe_settings_set_uint32, (void *, const char *, uint32_t, int, web_error **)) \
    WEB_FN(unsigned, wpe_view_compute_press_count, (void *, double, double, unsigned, uint32_t)) \
    WEB_FN(void, wpe_view_event, (void *, void *)) \
    WEB_FN(void, wpe_view_focus_in, (void *)) \
    WEB_FN(void, wpe_view_focus_out, (void *)) \
    WEB_FN(void, wpe_view_set_toplevel, (void *, void *)) \
    WEB_FN(void, wpe_view_set_visible, (void *, int)) \
    WEB_FN(void, g_action_activate, (void *, void *)) \
    WEB_FN(int, g_action_get_enabled, (void *)) \
    WEB_FN(void *, g_action_get_state, (void *)) \
    WEB_FN(const void *, g_bytes_get_data, (void *, size_t *)) \
    WEB_FN(void *, g_bytes_new, (const void *, size_t)) \
    WEB_FN(void *, g_bytes_ref, (void *)) \
    WEB_FN(void, g_bytes_unref, (void *)) \
    WEB_FN(void, g_error_free, (web_error *)) \
    WEB_FN(web_error *, g_error_new_literal, (uint32_t, int, const char *)) \
    WEB_FN(void *, g_file_new_for_path, (const char *)) \
    WEB_FN(void, g_free, (void *)) \
    WEB_FN(int64_t, g_get_monotonic_time, (void)) \
    WEB_FN(web_list *, g_list_append, (web_list *, void *)) \
    WEB_FN(void, g_list_free, (web_list *)) \
    WEB_FN(void, g_list_free_full, (web_list *, web_callback)) \
    WEB_FN(int, g_main_context_acquire, (void *)) \
    WEB_FN(void *, g_main_context_default, (void)) \
    WEB_FN(int, g_main_context_iteration, (void *, int)) \
    WEB_FN(int, g_main_context_prepare, (void *, int *)) \
    WEB_FN(int, g_main_context_query, (void *, int, int *, web_poll_fd *, int)) \
    WEB_FN(void, g_main_context_release, (void *)) \
    WEB_FN(void *, g_malloc, (size_t)) \
    WEB_FN(void *, g_memory_input_stream_new_from_bytes, (void *)) \
    WEB_FN(uint64_t, g_ascii_strtoull, (const char *, char **, unsigned)) \
    WEB_FN(void *, g_object_class_find_property, (void *, const char *)) \
    WEB_FN(void *, g_object_class_list_properties, (void *, unsigned *)) \
    WEB_FN(void, g_object_get_property, (void *, const char *, web_value *)) \
    WEB_FN(void, g_object_set_property, (void *, const char *, const web_value *)) \
    WEB_FN(void, g_object_get, (void *, const char *, ...)) \
    WEB_FN(void *, g_object_get_data, (void *, const char *)) \
    WEB_FN(size_t, g_object_get_type, (void)) \
    WEB_FN(void *, g_object_new, (size_t, const char *, ...)) \
    WEB_FN(void *, g_object_new_with_properties, (size_t, unsigned, const char **, const web_value *)) \
    WEB_FN(void *, g_object_ref, (void *)) \
    WEB_FN(void, g_object_set, (void *, const char *, ...)) \
    WEB_FN(void, g_object_set_data_full, (void *, const char *, void *, web_callback)) \
    WEB_FN(void, g_object_unref, (void *)) \
    WEB_FN(uint32_t, g_quark_from_string, (const char *)) \
    WEB_FN(const char *, g_quark_to_string, (uint32_t)) \
    WEB_FN(unsigned long, g_signal_connect_data, (void *, const char *, web_callback, void *, web_callback, int)) \
    WEB_FN(void, g_signal_emit_by_name, (void *, const char *, ...)) \
    WEB_FN(void, g_signal_handler_disconnect, (void *, unsigned long)) \
    WEB_FN(unsigned, g_signal_handlers_disconnect_matched, (void *, int, unsigned, uint32_t, void *, void *, void *)) \
    WEB_FN(unsigned, g_signal_lookup, (const char *, size_t)) \
    WEB_FN(int, g_snprintf, (char *, unsigned long, const char *, ...)) \
    WEB_FN(char *, g_strconcat, (const char *, ...)) \
    WEB_FN(char *, g_strdup, (const char *)) \
    WEB_FN(void, g_strfreev, (char **)) \
    WEB_FN(void *, g_string_append_len, (void *, const char *, ptrdiff_t)) \
    WEB_FN(char *, g_string_free, (void *, int)) \
    WEB_FN(void *, g_string_new, (const char *)) \
    WEB_FN(char *, g_strndup, (const char *, size_t)) \
    WEB_FN(char **, g_strsplit, (const char *, const char *, int)) \
    WEB_FN(int, g_type_check_instance_is_a, (void *, size_t)) \
    WEB_FN(void, g_type_query, (size_t, web_type_query *)) \
    WEB_FN(size_t, g_type_register_static_simple, (size_t, const char *, unsigned, web_callback, unsigned, web_callback, int)) \
    WEB_FN(long, g_utf8_strlen, (const char *, ptrdiff_t)) \
    WEB_FN(web_value *, g_value_init, (web_value *, size_t)) \
    WEB_FN(void, g_value_set_boolean, (web_value *, int)) \
    WEB_FN(void, g_value_set_enum, (web_value *, int)) \
    WEB_FN(void, g_value_set_object, (web_value *, void *)) \
    WEB_FN(void, g_value_set_string, (web_value *, const char *)) \
    WEB_FN(void, g_value_set_uint, (web_value *, unsigned)) \
    WEB_FN(void, g_value_unset, (web_value *)) \
    WEB_FN(void *, g_variant_dict_end, (void *)) \
    WEB_FN(void, g_variant_dict_insert_value, (void *, const char *, void *)) \
    WEB_FN(void *, g_variant_dict_new, (void *)) \
    WEB_FN(void, g_variant_dict_unref, (void *)) \
    WEB_FN(int, g_variant_get_boolean, (void *)) \
    WEB_FN(int, g_variant_is_of_type, (void *, const char *)) \
    WEB_FN(void *, g_variant_new_string, (const char *)) \
    WEB_FN(void *, g_variant_ref, (void *)) \
    WEB_FN(void, g_variant_unref, (void *)) \
    WEB_FN(void, soup_message_headers_append, (void *, const char *, const char *)) \
    WEB_FN(void *, soup_message_headers_new, (int)) \
    WEB_FN(void, webkit_fotone_web_view_set_suspended, (void *, int)) \
    WEB_FN(const char *, soup_tld_get_base_domain, (const char *, web_error **))

#endif
