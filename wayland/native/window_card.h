#ifndef SINGULARITY_MOTION_CARD_H
#define SINGULARITY_MOTION_CARD_H

#include <stdint.h>
#include "connection.h"

typedef void (*SingularityMotionCardDone)(void *user_data);

int singularity_motion_card_available(void);
void *singularity_motion_card_new(void *toplevel,
	SingularityMotionCardDone done, void *user_data, SintyDestroyFunc notify);
void singularity_motion_card_set_rect(void *card, int x, int y,
	int width, int height, int radius);
void singularity_motion_card_release(void *card, int minimize,
	int x, int y, int width, int height, int radius,
	int velocity_x, int velocity_y);
void singularity_motion_card_free(void *card);

#endif
