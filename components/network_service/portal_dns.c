#include "portal_dns.h"
#include "lwip/sockets.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

static const uint8_t gateway[] = {192, 168, 4, 1};

int portal_dns_open(const struct ifreq *interface)
{
    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return -1;
    const struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(53),
        .sin_addr.s_addr = inet_addr("192.168.4.1") };
    if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, interface, sizeof(*interface)) != 0 ||
        bind(fd, (const struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

void portal_dns_close(int fd)
{
    if (fd >= 0) close(fd);
}

static size_t answer(uint8_t *packet, size_t length, size_t capacity)
{
    // One uncompressed question in the setup hotspot's local DNS only.
    if (length < 17 || (packet[2] & 0xf8) || packet[4] || packet[5] != 1) return 0;
    size_t pos = 12;
    while (pos < length && packet[pos]) {
        unsigned label = packet[pos++];
        if (label > 63 || label > length - pos || pos + label > 267) return 0;
        pos += label;
    }
    if (pos >= length || length - pos < 5) return 0;
    ++pos;
    bool ipv4 = packet[pos] == 0 && packet[pos + 1] == 1 && packet[pos + 2] == 0 && packet[pos + 3] == 1;
    size_t end = pos + 4;
    packet[2] = 0x80 | (packet[2] & 1);
    packet[3] = 0;
    memset(packet + 6, 0, 6);
    if (!ipv4) return end;
    static const uint8_t rr[] = {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4};
    if (end + sizeof(rr) + sizeof(gateway) > capacity) return 0;
    packet[7] = 1;
    memcpy(packet + end, rr, sizeof(rr));
    memcpy(packet + end + sizeof(rr), gateway, sizeof(gateway));
    return end + sizeof(rr) + sizeof(gateway);
}

void portal_dns_poll(int fd)
{
    if (fd < 0) return;
    for (unsigned i = 0; i < 8; ++i) {
        struct sockaddr_in peer;
        socklen_t size = sizeof(peer);
        uint8_t packet[512];
        int received = recvfrom(fd, packet, sizeof(packet) - 16, MSG_DONTWAIT, (struct sockaddr *)&peer, &size);
        if (received <= 0) return;
        size_t response = answer(packet, received, sizeof(packet));
        if (response) sendto(fd, packet, response, 0, (const struct sockaddr *)&peer, size);
    }
}
