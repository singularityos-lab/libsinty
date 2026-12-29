#ifndef SINGULARITY_PROCESS_INFO_H
#define SINGULARITY_PROCESS_INFO_H

#include <stdint.h>
#include "connection.h"

int singularity_process_info_available(void);
int singularity_process_info_get_pid(void *toplevel, int *pid,
	unsigned int *source);

typedef void (*SingularityProcessInfoResumeFunc)(void *toplevel, void *user_data);

int singularity_process_info_watch_resume(SingularityProcessInfoResumeFunc func,
	void *user_data);
int singularity_process_info_watch_close(SingularityProcessInfoResumeFunc func,
	void *user_data);

#endif
