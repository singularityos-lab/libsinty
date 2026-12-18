#ifndef SINGULARITY_CLIPBOARD_WATCH_H
#define SINGULARITY_CLIPBOARD_WATCH_H

#include <stddef.h>
#include <stdint.h>

#define SINGULARITY_CLIPBOARD_IN 1u
#define SINGULARITY_CLIPBOARD_OUT 4u
#define SINGULARITY_CLIPBOARD_ERR 8u
#define SINGULARITY_CLIPBOARD_HUP 16u

typedef void (*SingularityClipboardFunc)(const char *mime, const uint8_t *data, size_t len, void *user_data);
typedef void (*SingularityOfferFunc)(void *offer);
typedef void (*SingularityAdvertiseFunc)(void *source, const char *mime);

int singularity_clipboard_watch_start(void *session, SingularityOfferFunc inspect,
                                      SingularityClipboardFunc func, void *user_data);
void singularity_clipboard_watch_stop(void *session);
int singularity_clipboard_watch_available(void);
int singularity_clipboard_has_mime(void *offer, const char *mime);
void singularity_clipboard_receive(void *offer, const char *mime, unsigned int limit);
void singularity_clipboard_offer(void *source, const char *mime);
int singularity_clipboard_set(const char *mime, const uint8_t *data, size_t len, SingularityAdvertiseFunc advertise);
int singularity_clipboard_send_paste(void);
int singularity_clipboard_fd_ready(int fd, uint32_t condition);
void sinty_wayland_watch_fd(int fd, uint32_t events);

#endif
