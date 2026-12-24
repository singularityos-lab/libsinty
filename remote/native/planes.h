#ifndef SINTY_REMOTE_PLANES_H
#define SINTY_REMOTE_PLANES_H

#include <stdint.h>

/*
 * The pictures of one guest screen, shown as subsurfaces of the window that
 * holds it. The buffers the guest drew into go to the compositor as they
 * are: nothing here reads, copies or redraws a pixel.
 */

uint64_t sinty_planes_new(uint64_t token);
void sinty_planes_free(uint64_t planes);

/* Hangs the pictures on the surface of a window, or on none when it is 0. */
void sinty_planes_attach(uint64_t planes, uint64_t surface);

/* Tells where the screen is in the window, in logical pixels, and how many
 * device pixels a logical one takes. */
void sinty_planes_place(uint64_t planes, int32_t x, int32_t y, int32_t width,
	int32_t height, double scale);

/* Takes the descriptor of a buffer the guest draws into. */
void sinty_planes_buffer(uint64_t planes, uint32_t id, int32_t fd);
void sinty_planes_forget(uint64_t planes, uint32_t id);

/* Returns the descriptor of a buffer, which stays with the planes, or -1. */
int32_t sinty_planes_descriptor(uint64_t planes, uint32_t id);

/* Begins (1) or ends (5) a look of the processor at the memory of a buffer. */
void sinty_planes_sync(int32_t fd, uint64_t flags);

/* A scene is begun, given its layers from the lowest up, and presented. */
void sinty_planes_begin(uint64_t planes, uint32_t serial, int32_t owed);
void sinty_planes_layer(uint64_t planes, uint32_t id, uint32_t format,
	int32_t x, int32_t y, uint32_t width, uint32_t height, uint32_t stride,
	uint32_t offset);
void sinty_planes_present(uint64_t planes);

/* Answers the guest for a window nobody sees, whose frames the compositor
 * does not ask for. Returns whether an answer is still owed. */
int32_t sinty_planes_late(uint64_t planes, uint32_t patience);

/* Called when the screen shows the scene and the buffers of the earlier ones
 * are free again. */
extern void sinty_remote_planes_done(uint64_t token, uint32_t serial);
extern uint64_t sinty_remote_display_address(void);

#endif
