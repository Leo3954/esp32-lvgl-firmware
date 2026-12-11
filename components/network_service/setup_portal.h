#pragma once

#include <stdbool.h>
#include "esp_http_server.h"

typedef struct { char ssid[33]; char password[64]; } network_credentials_t;
enum { PORTAL_NETWORK_LIMIT = 24 };
typedef struct { char name[33]; int8_t rssi; bool secured; } portal_network_t;
typedef struct {
    unsigned count;
    bool running;
    portal_network_t networks[PORTAL_NETWORK_LIMIT];
} portal_scan_t;

esp_err_t setup_portal_start(httpd_handle_t *server, struct ifreq *interface, const char *token,
                             bool (*submit)(const network_credentials_t *),
                             void (*get_scan)(portal_scan_t *), bool (*request_scan)(void));
