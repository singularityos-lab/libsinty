#ifndef SINGULARITY_STAGE_H
#define SINGULARITY_STAGE_H

#include <stdint.h>
#include "connection.h"

int singularity_stage_available(void);
void singularity_stage_set_hidden(void *toplevel, int hidden,
	int x, int y, int width, int height);

int singularity_stage_groups_supported(void);
void singularity_stage_set_group(void *toplevel, unsigned int group);
int singularity_stage_get_group(void *toplevel, unsigned int *group,
	int *hidden);

#endif
