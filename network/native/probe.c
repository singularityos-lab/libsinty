#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static socklen_t sinty_network_probe_addresses(const char *source, const char *target, unsigned short port,
					       struct sockaddr_storage *local, struct sockaddr_storage *remote)
{
	memset(local, 0, sizeof *local);
	memset(remote, 0, sizeof *remote);
	if (strchr(target, ':') != NULL) {
		struct sockaddr_in6 *from = (struct sockaddr_in6 *)local;
		struct sockaddr_in6 *to = (struct sockaddr_in6 *)remote;
		from->sin6_family = AF_INET6;
		to->sin6_family = AF_INET6;
		to->sin6_port = htons(port);
		if (inet_pton(AF_INET6, source, &from->sin6_addr) != 1 || inet_pton(AF_INET6, target, &to->sin6_addr) != 1)
			return 0;
		return sizeof *from;
	}
	struct sockaddr_in *from = (struct sockaddr_in *)local;
	struct sockaddr_in *to = (struct sockaddr_in *)remote;
	from->sin_family = AF_INET;
	to->sin_family = AF_INET;
	to->sin_port = htons(port);
	if (inet_pton(AF_INET, source, &from->sin_addr) != 1 || inet_pton(AF_INET, target, &to->sin_addr) != 1)
		return 0;
	return sizeof *from;
}

int sinty_network_probe_start(const char *device, const char *source, const char *target, unsigned short port)
{
	struct sockaddr_storage local;
	struct sockaddr_storage remote;
	const socklen_t size = sinty_network_probe_addresses(source, target, port, &local, &remote);
	if (size == 0)
		return -1;
	const int fd = socket(local.ss_family, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return -1;
	if (bind(fd, (const struct sockaddr *)&local, size) != 0 ||
	    setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, device, (socklen_t)(strlen(device) + 1)) != 0) {
		close(fd);
		return -1;
	}
	if (connect(fd, (const struct sockaddr *)&remote, size) != 0 && errno != EINPROGRESS) {
		close(fd);
		return -1;
	}
	return fd;
}

int sinty_network_probe_finish(int fd)
{
	int failure = 0;
	socklen_t size = sizeof failure;
	const int connected = getsockopt(fd, SOL_SOCKET, SO_ERROR, &failure, &size) == 0 && failure == 0;
	close(fd);
	return connected;
}

void sinty_network_probe_cancel(int fd)
{
	close(fd);
}
