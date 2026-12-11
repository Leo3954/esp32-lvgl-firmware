#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { NET_STARTING, NET_NO_NETWORK, NET_CONNECTING, NET_ONLINE, NET_OFFLINE,
               NET_SETUP, NET_SETUP_TEST, NET_SETUP_FAILED, NET_ERROR } net_state_t;

typedef struct {
    net_state_t state;
    char ssid[33];
    char access_point[24];
    char setup_key[13];
    char ip[16];
    uint8_t saved_count;
} net_status_t;

void network_service_start(void);
net_status_t network_status(void);
bool network_begin_setup(void);
bool network_cancel_setup(void);
bool network_reconnect(void);
void network_request_time_sync(void);
