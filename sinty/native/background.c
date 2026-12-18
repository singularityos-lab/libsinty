#define _GNU_SOURCE

#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#define IOPRIO_WHO_PROCESS 1
#define IOPRIO_CLASS_SHIFT 13
#define IOPRIO_CLASS_IDLE 3
#define BACKGROUND_NICE 19
#define MAX_DEPTH 8

typedef struct {
	int refs;
	pthread_mutex_t lock;
	int id;
	int thread;
	int normal_nice;
	int finished;
	int foreground;
} SintyBackground;

static int
current_tid(void)
{
	return (int) syscall(SYS_gettid);
}

static int
nice_of(int tid)
{
	errno = 0;
	int value = getpriority(PRIO_PROCESS, (id_t) tid);
	return errno != 0 ? 0 : value;
}

static int
set_io(int tid, int background)
{
#ifdef SYS_ioprio_set
	int value = background ? IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT : 0;
	return syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, tid, value) == 0;
#else
	return 0;
#endif
}

static void
allow_raise(int nice_value)
{
	struct rlimit limit;

	if (getrlimit(RLIMIT_NICE, &limit) != 0)
		return;
	rlim_t wanted = (rlim_t) (20 - nice_value);
	if (limit.rlim_cur >= wanted)
		return;
	limit.rlim_cur = limit.rlim_max == RLIM_INFINITY || limit.rlim_max >= wanted ? wanted : limit.rlim_max;
	setrlimit(RLIMIT_NICE, &limit);
}

static int
set_cpu(int tid, int nice_value)
{
	if (setpriority(PRIO_PROCESS, (id_t) tid, nice_value) == 0)
		return 1;
	if (errno != EPERM && errno != EACCES)
		return 0;
	allow_raise(nice_value);
	return setpriority(PRIO_PROCESS, (id_t) tid, nice_value) == 0;
}

static int
apply_task(int tid, int background, int normal_nice)
{
	int cpu = set_cpu(tid, background ? BACKGROUND_NICE : normal_nice);
	int io = set_io(tid, background);
	return cpu && io;
}

static int apply_tree(int pid, int background, int normal_nice, int depth);

static int
apply_children(const char *task_dir, int background, int normal_nice, int depth)
{
	char path[256];
	int ok = 1;

	snprintf(path, sizeof path, "%s/children", task_dir);
	FILE *file = fopen(path, "r");
	if (file == NULL)
		return 1;
	int child;
	while (fscanf(file, "%d", &child) == 1) {
		ok = apply_tree(child, background, normal_nice, depth + 1) && ok;
	}
	fclose(file);
	return ok;
}

static int
apply_tree(int pid, int background, int normal_nice, int depth)
{
	char dir_path[64];
	int ok = 1;
	int any = 0;

	if (depth > MAX_DEPTH)
		return 1;
	snprintf(dir_path, sizeof dir_path, "/proc/%d/task", pid);
	DIR *dir = opendir(dir_path);
	if (dir == NULL)
		return apply_task(pid, background, normal_nice);
	struct dirent *entry;
	while ((entry = readdir(dir)) != NULL) {
		if (entry->d_name[0] < '0' || entry->d_name[0] > '9')
			continue;
		int tid = atoi(entry->d_name);
		char task_dir[128];
		snprintf(task_dir, sizeof task_dir, "%s/%d", dir_path, tid);
		ok = apply_task(tid, background, normal_nice) && ok;
		ok = apply_children(task_dir, background, normal_nice, depth) && ok;
		any = 1;
	}
	closedir(dir);
	return any && ok;
}

static int
apply(SintyBackground *work, int background)
{
	if (work->id <= 0)
		return 0;
	if (work->thread)
		return apply_task(work->id, background, work->normal_nice);
	return apply_tree(work->id, background, work->normal_nice, 0);
}

void *
sinty_background_new(int id, int thread)
{
	SintyBackground *work = calloc(1, sizeof(*work));

	if (work == NULL)
		abort();
	work->refs = 1;
	pthread_mutex_init(&work->lock, NULL);
	work->id = id;
	work->thread = thread != 0;
	work->normal_nice = work->thread && id > 0 ? nice_of(id) : 0;
	if (id > 0)
		apply(work, 1);
	return work;
}

void *
sinty_background_ref(void *handle)
{
	SintyBackground *work = handle;

	__atomic_add_fetch(&work->refs, 1, __ATOMIC_ACQ_REL);
	return work;
}

void
sinty_background_unref(void *handle)
{
	SintyBackground *work = handle;

	if (work == NULL || __atomic_sub_fetch(&work->refs, 1, __ATOMIC_ACQ_REL) != 0)
		return;
	pthread_mutex_destroy(&work->lock);
	free(work);
}

int
sinty_background_current_tid(void)
{
	return current_tid();
}

void
sinty_background_lower_self(void)
{
#ifdef SYS_ioprio_set
	syscall(SYS_ioprio_set, IOPRIO_WHO_PROCESS, 0, IOPRIO_CLASS_IDLE << IOPRIO_CLASS_SHIFT);
#endif
	setpriority(PRIO_PROCESS, 0, BACKGROUND_NICE);
}

void
sinty_background_enter(void *handle)
{
	SintyBackground *work = handle;

	pthread_mutex_lock(&work->lock);
	if (!work->finished && work->id <= 0) {
		work->id = current_tid();
		work->thread = 1;
		work->normal_nice = nice_of(work->id);
		apply(work, !work->foreground);
	}
	pthread_mutex_unlock(&work->lock);
}

void
sinty_background_finish(void *handle)
{
	SintyBackground *work = handle;

	pthread_mutex_lock(&work->lock);
	if (!work->finished) {
		work->finished = 1;
		apply(work, 0);
	}
	pthread_mutex_unlock(&work->lock);
}

void
sinty_background_set_foreground(void *handle, int value)
{
	SintyBackground *work = handle;
	int wanted = value != 0;

	pthread_mutex_lock(&work->lock);
	if (!work->finished && wanted != work->foreground) {
		apply(work, !wanted);
		work->foreground = wanted;
	}
	pthread_mutex_unlock(&work->lock);
}

int
sinty_background_foreground(void *handle)
{
	SintyBackground *work = handle;

	pthread_mutex_lock(&work->lock);
	int value = work->foreground;
	pthread_mutex_unlock(&work->lock);
	return value;
}

int
sinty_background_finished(void *handle)
{
	SintyBackground *work = handle;

	pthread_mutex_lock(&work->lock);
	int value = work->finished;
	pthread_mutex_unlock(&work->lock);
	return value;
}
