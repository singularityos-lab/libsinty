#ifndef SINGULARITY_VKBD_H
#define SINGULARITY_VKBD_H

#include <glib.h>

gboolean singularity_typing_set_layout(const char *layout, const char *variant);
gboolean singularity_typing_ready(void);
gboolean singularity_typing_has_key(guint32 cp);
gboolean singularity_typing_upload(const char *custom);
void singularity_typing_press_layout(guint32 cp);
void singularity_typing_press_code(guint code);
void singularity_typing_flush(void);

#endif
