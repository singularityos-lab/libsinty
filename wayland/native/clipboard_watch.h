#ifndef SINGULARITY_CLIPBOARD_WATCH_H
#define SINGULARITY_CLIPBOARD_WATCH_H

#include <glib.h>

typedef void (*SingularityClipboardFunc)(const char *mime, GBytes *data, gpointer user_data);
typedef void (*SingularityOfferFunc)(gpointer offer);
typedef void (*SingularityAdvertiseFunc)(gpointer source, const char *mime);

gboolean singularity_clipboard_watch_start(gpointer session, SingularityOfferFunc inspect,
                                            SingularityClipboardFunc func, gpointer user_data);
void singularity_clipboard_watch_stop(gpointer session);
gboolean singularity_clipboard_watch_available(void);
gboolean singularity_clipboard_has_mime(gpointer offer, const char *mime);
void singularity_clipboard_receive(gpointer offer, const char *mime, guint limit);
void singularity_clipboard_offer(gpointer source, const char *mime);
gboolean singularity_clipboard_set(const char *mime, GBytes *data, SingularityAdvertiseFunc advertise);
gboolean singularity_clipboard_send_paste(void);

#endif
