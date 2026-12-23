#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

void sinty_release_memory(void)
{
#if defined(__GLIBC__)
	malloc_trim(0);
#endif
}

const char *sinty_passwd_home(void)
{
	struct passwd *account = getpwuid(getuid());

	return account ? account->pw_dir : NULL;
}


int sinty_write_command_input(int fd, const unsigned char *data, size_t length)
{
	sigset_t blocked, previous, pending;
	int error = 0;
	int already_pending;

	sigemptyset(&blocked);
	sigaddset(&blocked, SIGPIPE);
	error = pthread_sigmask(SIG_BLOCK, &blocked, &previous);
	if (error != 0)
		return error;
	already_pending = sigpending(&pending) == 0 &&
		sigismember(&pending, SIGPIPE) == 1;

	while (length != 0) {
		size_t chunk = length > 65536 ? 65536 : length;
		ssize_t written = write(fd, data, chunk);

		if (written > 0) {
			data += (size_t)written;
			length -= (size_t)written;
			continue;
		}
		if (written < 0 && errno == EINTR)
			continue;
		error = written < 0 ? errno : EIO;
		break;
	}

	if (error == EPIPE && !already_pending) {
		const struct timespec zero = { 0, 0 };

		while (sigtimedwait(&blocked, NULL, &zero) == -1 && errno == EINTR)
			;
	}
	pthread_sigmask(SIG_SETMASK, &previous, NULL);
	return error == EPIPE ? 0 : error;
}

static int leave_standard_streams(int fd)
{
	int copy;

	if (fd > STDERR_FILENO)
		return fd;
	copy = fcntl(fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
	close(fd);
	return copy;
}

/* Starts a program that ends with this one. A negative output is /dev/null. */
int sinty_start_bound_program(char *const argv[], int output, int *error)
{
	int pipe_fds[2];
	int reader, writer;
	pid_t child, parent = getpid();
	ssize_t received;

	*error = 0;
	if (pipe2(pipe_fds, O_CLOEXEC) < 0) {
		*error = errno;
		return -1;
	}

	reader = leave_standard_streams(pipe_fds[0]);
	writer = leave_standard_streams(pipe_fds[1]);
	if (reader < 0 || writer < 0) {
		*error = errno;
		if (reader >= 0)
			close(reader);
		if (writer >= 0)
			close(writer);
		return -1;
	}

	child = fork();
	if (child == 0) {
		int failure, quiet;

		close(reader);
		if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0)
			goto failed;
		if (getppid() != parent)
			_exit(127);
		quiet = open("/dev/null", O_RDWR);
		if (quiet < 0)
			goto failed;
		if (dup2(quiet, STDIN_FILENO) < 0 ||
		    dup2(output < 0 ? quiet : output, STDOUT_FILENO) < 0 ||
		    dup2(output < 0 ? quiet : output, STDERR_FILENO) < 0)
			goto failed;
		if (quiet > STDERR_FILENO)
			close(quiet);
		execvp(argv[0], argv);
failed:
		failure = errno;
		while (write(writer, &failure, sizeof(failure)) < 0 &&
		       errno == EINTR)
			;
		_exit(127);
	}

	*error = errno;
	close(writer);
	if (child < 0) {
		close(reader);
		return -1;
	}
	do {
		received = read(reader, error, sizeof(*error));
	} while (received < 0 && errno == EINTR);
	close(reader);
	if (received == 0) {
		*error = 0;
		return child;
	}
	if (received != (ssize_t)sizeof(*error)) {
		*error = EIO;
		kill(child, SIGKILL);
	}
	while (waitpid(child, NULL, 0) < 0 && errno == EINTR)
		;
	return -1;
}

int sinty_start_session_helper(char *const argv[], int *error)
{
	return sinty_start_bound_program(argv, -1, error);
}

int sinty_file_stamp(const char *path, int64_t *size, int64_t *seconds,
                    int32_t *micros)
{
    struct stat status;
    if (stat(path, &status) != 0)
        return errno;

    *size = status.st_size;
    *seconds = status.st_mtim.tv_sec;
    *micros = status.st_mtim.tv_nsec / 1000;
    return 0;
}

int64_t sinty_realtime_micros(void)
{
    struct timespec time;
    if (clock_gettime(CLOCK_REALTIME, &time) != 0)
        return 0;
    return time.tv_sec * INT64_C(1000000) + time.tv_nsec / 1000;
}

void sinty_local_time(int64_t epoch, int32_t *parts)
{
    time_t time = epoch;
    struct tm local;
    if (!localtime_r(&time, &local))
        return;

    parts[0] = local.tm_sec;
    parts[1] = local.tm_min;
    parts[2] = local.tm_hour;
    parts[3] = local.tm_mday;
    parts[4] = local.tm_mon;
    parts[5] = local.tm_year;
    parts[6] = local.tm_wday;
}

int sinty_local_date_stamp(int year, int month, int day, int hour, int64_t *stamp)
{
    struct tm local = {
        .tm_year = year - 1900,
        .tm_mon = month - 1,
        .tm_mday = day,
        .tm_hour = hour,
        .tm_isdst = -1,
    };
    *stamp = mktime(&local);
    return local.tm_year == year - 1900 && local.tm_mon == month - 1 && local.tm_mday == day;
}
