#define _GNU_SOURCE

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static size_t
sinty_sealed_uvarint(uint8_t *buffer, size_t at, uint64_t value)
{
	while (value >= 0x80) {
		buffer[at++] = (uint8_t)(value | 0x80);
		value >>= 7;
	}
	buffer[at++] = (uint8_t)value;
	return at;
}

int
sinty_sealed_send(const char *path, uint32_t component, uint32_t code,
		  uint32_t count, uint64_t first, uint64_t second,
		  uint64_t third)
{
	uint8_t record[4 + 4 * 10];
	uint64_t values[3] = { first, second, third };
	struct sockaddr_un address;
	size_t length = 0;
	size_t limit = strlen(path);
	int handle;
	ssize_t sent;

	if (count > 3 || limit >= sizeof(address.sun_path))
		return -1;
	record[length++] = (uint8_t)component;
	record[length++] = (uint8_t)code;
	record[length++] = (uint8_t)count;
	length = sinty_sealed_uvarint(record, length, 0);
	for (uint32_t index = 0; index < count; index++)
		length = sinty_sealed_uvarint(record, length, values[index]);

	memset(&address, 0, sizeof(address));
	address.sun_family = AF_UNIX;
	memcpy(address.sun_path, path, limit);
	handle = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (handle < 0)
		return -1;
	sent = sendto(handle, record, length, 0, (struct sockaddr *)&address,
		      sizeof(address));
	close(handle);
	return sent == (ssize_t)length ? 0 : -1;
}
