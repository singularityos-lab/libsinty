#ifndef SINGULARITY_XWL_ICON_H
#define SINGULARITY_XWL_ICON_H

#include <stdint.h>

/* Return the largest _NET_WM_ICON image of the XWayland window matching app_id
 * (WM_CLASS) or title (_NET_WM_NAME) as straight-alpha B8G8R8A8 rows, width * 4
 * bytes each, or NULL if none. The caller releases the pixels with free(). */
uint8_t *singularity_xwayland_icon(const char *app_id, const char *title,
                                   int *width, int *height);

/* Whether an X11 application has made the compositor start XWayland. */
int singularity_xwayland_running(void);

/* XID of the active X11 (XWayland) window, or 0 if none. */
uint32_t singularity_xwayland_active_window(void);

#endif
