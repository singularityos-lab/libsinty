#define _GNU_SOURCE
#include <arpa/inet.h>
#include <foundation/runtime.h>
#include <netinet/in.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Tells the address this computer would use to reach a target; no packet is sent. */
void sinty_live_route_address(const fdn_string *target, uint16_t port, fdn_string *found)
{
    char name[INET_ADDRSTRLEN] = "";
    char shown[INET_ADDRSTRLEN] = "";
    struct sockaddr_in there = { .sin_family = AF_INET, .sin_port = htons(port) };
    struct sockaddr_in here = { 0 };
    socklen_t length = sizeof here;
    int descriptor;

    if (!target->data || target->length >= sizeof name)
        return;
    memcpy(name, target->data, target->length);
    if (inet_pton(AF_INET, name, &there.sin_addr) != 1)
        return;
    descriptor = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (descriptor < 0)
        return;
    if (connect(descriptor, (struct sockaddr *)&there, sizeof there) == 0 &&
        getsockname(descriptor, (struct sockaddr *)&here, &length) == 0 &&
        inet_ntop(AF_INET, &here.sin_addr, shown, sizeof shown)) {
        fdn_string source = fdn_string_static(shown, strlen(shown));
        *found = foundation_runtime_string_copy(&source);
    }
    close(descriptor);
}
