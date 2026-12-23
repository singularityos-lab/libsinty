#pragma once

#include "base.h"

typedef struct _RdDisplay RdDisplay;
typedef struct _RdScreen RdScreen;

typedef void (*RdFrameFunc) (void *user_data, const uint8_t *data, int width, int height, int stride,
                             const int *damage, int n_damage);
typedef void (*RdStoppedFunc) (void *user_data);
typedef void (*RdOutputsFunc) (void *user_data);
typedef void (*RdClipboardFunc) (void *user_data, char **mime_types, bool own);
typedef void (*RdSendFunc) (void *user_data, const char *mime_type, int fd);

typedef void (*RdIdleFunc) (void *user_data);

RdDisplay *rd_display_new (void);
int rd_display_fd (RdDisplay *display);
bool rd_display_ready (RdDisplay *display, unsigned condition);
void rd_display_on_idle (RdDisplay *display, RdIdleFunc func, void *user_data);
void rd_display_run_idle (RdDisplay *display);
void rd_display_free (RdDisplay *display);

bool rd_display_can_capture (RdDisplay *display);
bool rd_display_can_inject (RdDisplay *display);
bool rd_display_can_clipboard (RdDisplay *display);

char **rd_display_get_outputs (RdDisplay *display);
bool rd_display_get_output_info (RdDisplay *display, const char *name, char **description, int *x, int *y,
                                     int *width, int *height, double *scale);
void rd_display_watch_outputs (RdDisplay *display, RdOutputsFunc func, void *user_data);

RdScreen *rd_screen_new (RdDisplay *display, const char *output, bool paint_cursor, RdFrameFunc frame_func,
                         void *frame_data, RdStoppedFunc stopped_func, void *stopped_data);
void rd_screen_free (RdScreen *screen);
int rd_screen_get_width (RdScreen *screen);
int rd_screen_get_height (RdScreen *screen);
void rd_screen_pointer_motion (RdScreen *screen, double x, double y);

void rd_display_pointer_motion_output (RdDisplay *display, const char *output, double x, double y);
void rd_display_pointer_motion (RdDisplay *display, double dx, double dy);
void rd_display_pointer_button (RdDisplay *display, uint32_t button, bool pressed);
void rd_display_pointer_axis (RdDisplay *display, uint32_t axis, double value);
void rd_display_pointer_axis_discrete (RdDisplay *display, uint32_t axis, int steps);
bool rd_display_keysym (RdDisplay *display, uint32_t keysym, bool pressed);
void rd_display_keycode (RdDisplay *display, uint32_t keycode, bool pressed);
void rd_display_release_all (RdDisplay *display);
char *rd_display_get_keymap_layouts (RdDisplay *display);

void rd_display_watch_clipboard (RdDisplay *display, RdClipboardFunc func, void *user_data);
void rd_display_offer_clipboard (RdDisplay *display, char **mime_types, RdSendFunc func, void *user_data);
void rd_display_set_clipboard_text (RdDisplay *display, const char *text);
bool rd_display_receive_clipboard (RdDisplay *display, const char *mime_type, int fd);
char *rd_display_text_mime_type (RdDisplay *display);
void rd_free_texts (char **texts);
void rd_display_offer_clipboard_lines (RdDisplay *display, const char *lines, RdSendFunc func, void *user_data);
