#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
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

int sinty_start_session_helper(char *const argv[], int *error)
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
		    dup2(quiet, STDOUT_FILENO) < 0 ||
		    dup2(quiet, STDERR_FILENO) < 0)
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
