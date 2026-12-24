#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
	char *path;
	int mode;
	pthread_mutex_t mutex;
	pthread_cond_t settled;
	char *pending;
	int busy;
	int refs;
} sinty_durable_file;

static pthread_mutex_t sinty_durable_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t sinty_durable_idle = PTHREAD_COND_INITIALIZER;
static int sinty_durable_running;

static void
sinty_durable_count(int change)
{
	pthread_mutex_lock(&sinty_durable_lock);
	sinty_durable_running += change;
	if (sinty_durable_running == 0)
		pthread_cond_broadcast(&sinty_durable_idle);
	pthread_mutex_unlock(&sinty_durable_lock);
}

void
sinty_durable_finish(void)
{
	pthread_mutex_lock(&sinty_durable_lock);
	while (sinty_durable_running > 0)
		pthread_cond_wait(&sinty_durable_idle, &sinty_durable_lock);
	pthread_mutex_unlock(&sinty_durable_lock);
}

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

static char *
sinty_durable_dirname(const char *path)
{
	const char *slash = strrchr(path, '/');
	size_t length;
	char *directory;

	if (slash == NULL)
		return strdup(".");
	while (slash > path && *slash == '/')
		slash--;
	length = (size_t)(slash - path) + 1;
	directory = malloc(length + 1);
	if (directory == NULL)
		abort();
	memcpy(directory, path, length);
	directory[length] = '\0';
	return directory;
}

static void
sinty_durable_mkdir_with_parents(const char *path, int mode)
{
	char *copy = strdup(path);
	char *cursor;

	if (copy == NULL)
		abort();
	cursor = copy;
	while (*cursor == '/')
		cursor++;
	for (;;) {
		char *next = strchr(cursor, '/');
		struct stat info;

		if (next != NULL)
			*next = '\0';
		if (stat(copy, &info) != 0) {
			if (mkdir(copy, mode) != 0 && errno != EEXIST) {
				free(copy);
				return;
			}
		} else if (!S_ISDIR(info.st_mode)) {
			free(copy);
			return;
		}
		if (next == NULL)
			break;
		*next = '/';
		cursor = next + 1;
		while (*cursor == '/')
			cursor++;
		if (*cursor == '\0')
			break;
	}
	free(copy);
}

static int
sinty_durable_mkstemp(char *template, int mode)
{
	static const char letters[] =
		"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	size_t length = strlen(template);
	char *suffix = template + length - 6;
	int attempt;

	for (attempt = 0; attempt < 100; attempt++) {
		unsigned char random[6];
		int index;
		int fd;

		if (getrandom(random, sizeof(random), 0) != sizeof(random))
			abort();
		for (index = 0; index < 6; index++)
			suffix[index] = letters[random[index] % 62];
		fd = open(template, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, mode);
		if (fd >= 0)
			return fd;
		if (errno != EEXIST)
			return -1;
	}
	errno = EEXIST;
	return -1;
}

static void
sinty_durable_warn(const char *format, const char *first, const char *second,
		   int number)
{
	char message[4096];

	if (second == NULL)
		snprintf(message, sizeof(message), format, first,
			 strerror(number));
	else
		snprintf(message, sizeof(message), format, first, second,
			 strerror(number));
	fprintf(stderr, "WARNING **: %s\n", message);
}

static void
sinty_durable_file_store(sinty_durable_file *file, const char *contents)
{
	char *directory = sinty_durable_dirname(file->path);
	size_t length = strlen(contents);
	size_t size = strlen(file->path) + 8;
	char *temporary = malloc(size);
	int fd;
	int number;

	if (temporary == NULL)
		abort();
	sinty_durable_mkdir_with_parents(directory, 0700);
	snprintf(temporary, size, "%s.XXXXXX", file->path);
	fd = sinty_durable_mkstemp(temporary, file->mode);
	if (fd == -1) {
		sinty_durable_warn("Failed to create file \u201c%s\u201d: %s",
				   temporary, NULL, errno);
		goto out;
	}
	if (length > 0)
		(void)fallocate(fd, 0, 0, (off_t)length);
	while (length > 0) {
		ssize_t written = write(fd, contents, length);

		if (written < 0) {
			number = errno;
			if (number == EINTR)
				continue;
			sinty_durable_warn("Failed to write file \u201c%s\u201d: write() failed: %s",
					   temporary, NULL, number);
			close(fd);
			unlink(temporary);
			goto out;
		}
		contents += written;
		length -= (size_t)written;
	}
	if (fsync(fd) != 0) {
		number = errno;
		sinty_durable_warn("Failed to write file \u201c%s\u201d: fsync() failed: %s",
				   temporary, NULL, number);
		close(fd);
		unlink(temporary);
		goto out;
	}
	if (close(fd) != 0) {
		number = errno;
		sinty_durable_warn("Failed to close file \u201c%s\u201d: %s",
				   temporary, NULL, number);
		unlink(temporary);
		goto out;
	}
	if (rename(temporary, file->path) != 0) {
		number = errno;
		sinty_durable_warn("Failed to rename file \u201c%s\u201d to \u201c%s\u201d: g_rename() failed: %s",
				   temporary, file->path, number);
		unlink(temporary);
		goto out;
	}
	fd = open(directory, O_RDONLY | O_CLOEXEC, 0);
	if (fd >= 0) {
		fsync(fd);
		close(fd);
	}
out:
	free(temporary);
	free(directory);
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
			sinty_durable_count(-1);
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
		sinty_durable_count(1);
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
