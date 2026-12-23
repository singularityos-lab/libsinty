#define _GNU_SOURCE

#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int has_ipv4_default(void)
{
    char line[512];
    char device[64];
    unsigned destination, gateway, flags, mask;
    int refs, uses, metric, found = 0;
    FILE *table = fopen("/proc/net/route", "re");

    if (table == NULL)
        return 0;
    while (!found && fgets(line, sizeof line, table) != NULL) {
        if (sscanf(line, "%63s %x %x %x %d %d %d %x", device, &destination, &gateway, &flags, &refs, &uses, &metric, &mask) != 8)
            continue;
        found = destination == 0 && mask == 0 && (flags & 0x0001) != 0 && (flags & 0x0200) == 0;
    }
    fclose(table);
    return found;
}

static int has_ipv6_default(void)
{
    char line[512];
    char destination[33];
    char device[64];
    unsigned prefix, flags;
    int found = 0;
    FILE *table = fopen("/proc/net/ipv6_route", "re");

    if (table == NULL)
        return 0;
    while (!found && fgets(line, sizeof line, table) != NULL) {
        if (sscanf(line, "%32s %x %*s %*x %*s %*x %*x %*x %x %63s", destination, &prefix, &flags, device) != 4)
            continue;
        found = prefix == 0 && strspn(destination, "0") == 32 && (flags & 0x0001) != 0 && (flags & 0x0200) == 0 && strcmp(device, "lo") != 0;
    }
    fclose(table);
    return found;
}

int32_t sinty_network_has_default_route(void)
{
    return has_ipv4_default() || has_ipv6_default();
}

int32_t sinty_network_watch_open(void)
{
    struct sockaddr_nl address = { .nl_family = AF_NETLINK, .nl_groups = RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE };
    int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_ROUTE);

    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *) &address, sizeof address) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void sinty_network_watch_drain(int32_t fd)
{
    char buffer[8192];

    while (recv(fd, buffer, sizeof buffer, MSG_DONTWAIT) > 0) {
    }
}
