#pragma once

#include <net/if.h>

int portal_dns_open(const struct ifreq *interface);
void portal_dns_poll(int fd);
void portal_dns_close(int fd);
