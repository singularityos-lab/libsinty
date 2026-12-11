#include <stdlib.h>

typedef void (*sinty_job_fn)(void *data);

typedef void (*sinty_task_thread_fn)(void *task, void *source, void *data,
				     void *cancellable);

typedef void (*sinty_ready_fn)(void *source, void *result, void *data);

void *g_task_new(void *source, void *cancellable, sinty_ready_fn callback,
		 void *data);
void g_task_set_task_data(void *task, void *data, void (*destroy)(void *));
void g_task_run_in_thread(void *task, sinty_task_thread_fn function);
void g_object_unref(void *object);

struct sinty_job {
	sinty_job_fn work;
	void *work_data;
	sinty_job_fn work_destroy;
	sinty_job_fn done;
	void *done_data;
	sinty_job_fn done_destroy;
};

static void sinty_job_thread(void *task, void *source, void *data,
			     void *cancellable)
{
	struct sinty_job *job = data;

	(void)task;
	(void)source;
	(void)cancellable;
	job->work(job->work_data);
}

static void sinty_job_ready(void *source, void *result, void *data)
{
	struct sinty_job *job = data;

	(void)source;
	(void)result;
	job->done(job->done_data);
	if (job->work_destroy)
		job->work_destroy(job->work_data);
	if (job->done_destroy)
		job->done_destroy(job->done_data);
	free(job);
}

int sinty_worker_run(sinty_job_fn work, void *work_data,
		     sinty_job_fn work_destroy, sinty_job_fn done,
		     void *done_data, sinty_job_fn done_destroy)
{
	struct sinty_job *job = calloc(1, sizeof(*job));
	void *task;

	if (!job)
		return 0;
	job->work = work;
	job->work_data = work_data;
	job->work_destroy = work_destroy;
	job->done = done;
	job->done_data = done_data;
	job->done_destroy = done_destroy;
	task = g_task_new(0, 0, sinty_job_ready, job);
	g_task_set_task_data(task, job, 0);
	g_task_run_in_thread(task, sinty_job_thread);
	g_object_unref(task);
	return 1;
}
