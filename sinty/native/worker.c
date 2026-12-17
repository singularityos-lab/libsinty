#include <pthread.h>
#include <stdlib.h>

typedef void (*sinty_job_fn)(void *data);

struct sinty_job {
	sinty_job_fn work;
	void *data;
	sinty_job_fn destroy;
};

static void *sinty_job_thread(void *data)
{
	struct sinty_job *job = data;

	job->work(job->data);
	job->destroy(job->data);
	free(job);
	return NULL;
}

int sinty_worker_run(sinty_job_fn work, void *data, sinty_job_fn destroy)
{
	struct sinty_job *job = malloc(sizeof(*job));
	pthread_attr_t attributes;
	pthread_t thread;
	int status;

	if (!job) {
		destroy(data);
		return 0;
	}
	*job = (struct sinty_job){work, data, destroy};
	status = pthread_attr_init(&attributes);
	if (status == 0) {
		status = pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
		if (status == 0)
			status = pthread_create(&thread, &attributes, sinty_job_thread, job);
		pthread_attr_destroy(&attributes);
	}
	if (status == 0)
		return 1;
	destroy(data);
	free(job);
	return 0;
}
