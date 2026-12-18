#ifndef SINGULARITY_VPOINTER_H
#define SINGULARITY_VPOINTER_H

#include <stdint.h>

int singularity_vpointer_available(void);
void singularity_vpointer_move(double dx, double dy);
void singularity_vpointer_button(unsigned int button, int pressed);
void singularity_vpointer_click(unsigned int button);
void singularity_vpointer_scroll(double dx, double dy);

#endif
