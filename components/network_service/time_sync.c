#include "time_sync.h"
#include "network_service.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <time.h>

static const char *const servers[] = {"ntp.aliyun.com", "time.cloudflare.com", "pool.ntp.org"};
static const char *const date_sources[] = {"https://www.aliyun.com/", "https://www.cloudflare.com/time/"};
enum { SERVER_COUNT = sizeof(servers) / sizeof(servers[0]) };
static const char *TAG = "time_sync";
static atomic_bool received_ntp, manual_retry, https_running;
static bool active, online_before;
static unsigned attempt;
static int64_t next_ntp, next_https;

void network_request_time_sync(void)
{
    atomic_store(&manual_retry, true);
}

static void synced(struct timeval *tv)
{
    atomic_store(&received_ntp, true);
    ESP_LOGI(TAG, "NTP clock synchronized: %lld", (long long)tv->tv_sec);
}

typedef struct {
    time_t timestamp;
    bool stale;
} http_clock_t;

static bool leap_year(int year)
{
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static time_t http_timestamp(const char *date)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const unsigned lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (strlen(date) != 29 || date[3] != ',' || strcmp(date + 25, " GMT") != 0) return 0;
    int day, year, hour, minute, second;
    if (sscanf(date + 5, "%2d %*3s %4d %2d:%2d:%2d", &day, &year, &hour, &minute, &second) != 5 ||
        year < 2024 || year > 2099 || hour < 0 || hour > 23 || minute < 0 || minute > 59 ||
        second < 0 || second > 59) return 0;
    unsigned month = 0;
    while (month < 12 && strncmp(date + 8, months + month * 3, 3) != 0) ++month;
    bool leap = leap_year(year);
    if (month == 12 || day < 1 || day > lengths[month] + (leap && month == 1)) return 0;
    time_t days = day - 1;
    for (int y = 1970; y < year; ++y) days += 365 + leap_year(y);
    for (unsigned m = 0; m < month; ++m) days += lengths[m] + (leap && m == 1);
    return ((days * 24 + hour) * 60 + minute) * 60 + second;
}

static esp_err_t read_header(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_HEADER) return ESP_OK;
    http_clock_t *clock = event->user_data;
    if (strcasecmp(event->header_key, "Date") == 0) {
        clock->timestamp = http_timestamp(event->header_value);
    } else if (strcasecmp(event->header_key, "Age") == 0) {
        clock->stale = strtoul(event->header_value, NULL, 10) > 30;
    }
    return ESP_OK;
}

static void fetch_http_time(void *unused)
{
    (void)unused;
    for (unsigned i = 0; i < sizeof(date_sources) / sizeof(date_sources[0]); ++i) {
        if (time(NULL) >= 1577836800 || network_status().state != NET_ONLINE) break;
        http_clock_t clock = {0};
        esp_http_client_config_t config = {
            .url = date_sources[i], .method = HTTP_METHOD_HEAD, .timeout_ms = 3500,
            .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true,
            .event_handler = read_header, .user_data = &clock,
        };
        esp_http_client_handle_t http = esp_http_client_init(&config);
        if (!http) continue;
        esp_http_client_set_header(http, "Cache-Control", "no-cache");
        esp_err_t err = esp_http_client_perform(http);
        int status = esp_http_client_get_status_code(http);
        esp_http_client_cleanup(http);
        if (err == ESP_OK && status >= 200 && status < 400 && !clock.stale && clock.timestamp > 0) {
            if (time(NULL) < 1577836800 && network_status().state == NET_ONLINE) {
                struct timeval approximate = { .tv_sec = clock.timestamp };
                if (settimeofday(&approximate, NULL) == 0) ESP_LOGI(TAG, "Clock seeded from HTTPS Date");
            }
            break;
        }
    }
    atomic_store(&https_running, false);
    vTaskDelete(NULL);
}

void time_sync_update(bool online)
{
    if (!online) {
        if (active) esp_netif_sntp_deinit();
        active = online_before = false;
        return;
    }

    int64_t now = esp_timer_get_time();
    bool retry = atomic_exchange(&manual_retry, false);
    if (!online_before || retry) {
        online_before = true;
        atomic_store(&received_ntp, false);
        attempt = 0;
        next_ntp = now;
        next_https = now + (retry ? 0 : 5000000);
    }
    if (!atomic_load(&received_ntp) && now >= next_ntp) {
        if (active) esp_netif_sntp_deinit();
        const char *server = servers[attempt % SERVER_COUNT];
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(server);
        config.sync_cb = synced;
        active = esp_netif_sntp_init(&config) == ESP_OK;
        ESP_LOGI(TAG, "NTP %s: %s", server, active ? "request started" : "start failed");
        ++attempt;
        next_ntp = now + (attempt % SERVER_COUNT == 0 ? 30000000 : 8000000);
    }
    if (now >= next_https && time(NULL) < 1577836800 && !atomic_exchange(&https_running, true)) {
        next_https = now + 45000000;
        if (xTaskCreate(fetch_http_time, "https_time", 8192, NULL, 3, NULL) != pdPASS) atomic_store(&https_running, false);
    }
}
