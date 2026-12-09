#define _GNU_SOURCE

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	unsigned int domain;
	int code;
	char *message;
} sinty_durable_error;

extern char *g_path_get_dirname(const char *path);
extern int g_mkdir_with_parents(const char *path, int mode);
extern int g_file_set_contents_full(const char *path, const char *contents,
				    long length, int flags, int mode,
				    sinty_durable_error **error);
extern void g_error_free(sinty_durable_error *error);
extern void g_free(void *memory);
extern void g_log(const char *domain, int level, const char *format, ...);

enum {
	SINTY_DURABLE_CONSISTENT = 1,
	SINTY_DURABLE_LOG_WARNING = 1 << 4,
};

typedef struct {
	char *path;
	int mode;
	pthread_mutex_t mutex;
	pthread_cond_t settled;
	char *pending;
	int busy;
	int refs;
} sinty_durable_file;

static void
sinty_durable_file_unref(sinty_durable_file *file)
{
	if (__atomic_sub_fetch(&file->refs, 1, __ATOMIC_ACQ_REL) != 0)
		return;
	pthread_mutex_destroy(&file->mutex);
	pthread_cond_destroy(&file->settled);
	free(file->pending);
	free(file->path);
	free(file);
}

static void
sinty_durable_file_store(sinty_durable_file *file, const char *contents)
{
	char *directory = g_path_get_dirname(file->path);
	sinty_durable_error *error = NULL;

	g_mkdir_with_parents(directory, 0700);
	g_free(directory);
	if (!g_file_set_contents_full(file->path, contents, -1,
				      SINTY_DURABLE_CONSISTENT, file->mode,
				      &error)) {
		g_log(NULL, SINTY_DURABLE_LOG_WARNING, "%s: %s", file->path,
		      error->message);
		g_error_free(error);
	}
}

static void *
sinty_durable_file_drain(void *data)
{
	sinty_durable_file *file = data;

	for (;;) {
		char *contents;

		pthread_mutex_lock(&file->mutex);
		contents = file->pending;
		file->pending = NULL;
		if (contents == NULL) {
			file->busy = 0;
			pthread_cond_broadcast(&file->settled);
			pthread_mutex_unlock(&file->mutex);
			sinty_durable_file_unref(file);
			return NULL;
		}
		pthread_mutex_unlock(&file->mutex);
		sinty_durable_file_store(file, contents);
		free(contents);
	}
}

void *
sinty_durable_file_new(const char *path, int mode)
{
	sinty_durable_file *file = calloc(1, sizeof(*file));

	if (file == NULL)
		abort();
	file->path = strdup(path);
	if (file->path == NULL)
		abort();
	file->mode = mode;
	file->refs = 1;
	pthread_mutex_init(&file->mutex, NULL);
	pthread_cond_init(&file->settled, NULL);
	return file;
}

void
sinty_durable_file_write(void *handle, const char *contents)
{
	sinty_durable_file *file = handle;
	char *copy = strdup(contents);
	pthread_t thread;

	if (copy == NULL)
		abort();
	pthread_mutex_lock(&file->mutex);
	free(file->pending);
	file->pending = copy;
	if (!file->busy) {
		file->busy = 1;
		__atomic_add_fetch(&file->refs, 1, __ATOMIC_ACQ_REL);
		if (pthread_create(&thread, NULL, sinty_durable_file_drain,
				   file) != 0)
			abort();
		pthread_setname_np(thread, "durable-file");
		pthread_detach(thread);
	}
	pthread_mutex_unlock(&file->mutex);
}

void
sinty_durable_file_flush(void *handle)
{
	sinty_durable_file *file = handle;

	pthread_mutex_lock(&file->mutex);
	while (file->busy)
		pthread_cond_wait(&file->settled, &file->mutex);
	pthread_mutex_unlock(&file->mutex);
}

void
sinty_durable_file_free(void *handle)
{
	sinty_durable_file_unref(handle);
}
