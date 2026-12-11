#include "network_service.h"
#include "setup_portal.h"
#include "portal_dns.h"
#include "time_sync.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include <limits.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { JOIN_MS = 15000, RETRY_MS = 10000, SETUP_MS = 300000, SAVED_LIMIT = 5, PROFILES_VERSION = 1 };
typedef enum { START_SETUP, STOP_SETUP, RECONNECT, NEW_CREDENTIALS, RESCAN } command_type_t;
typedef struct { command_type_t type; network_credentials_t credentials; } command_t;
static QueueHandle_t requests;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static net_status_t published;
static atomic_bool ip_assigned;
static atomic_uint join_failure;
static atomic_bool scan_done;
static portal_scan_t available;
static const char *TAG = "network";

typedef struct {
    uint8_t version, count;
    network_credentials_t entries[SAVED_LIMIT];
} saved_networks_t;

typedef struct {
    esp_netif_t *sta, *ap;
    httpd_handle_t portal;
    int dns;
    struct ifreq portal_interface;
    nvs_handle_t storage;
    saved_networks_t saved;
    network_credentials_t candidate;
    unsigned pending;
    int signal[SAVED_LIMIT];
    net_status_t info;
    char token[17];
    TickType_t attempt_tick, setup_tick, scan_tick;
    bool storage_ready, trying, setup, scanning;
} supervisor_t;

static void publish(supervisor_t *net, net_state_t state)
{
    net->info.state = state;
    net->info.saved_count = net->saved.count;
    portENTER_CRITICAL(&lock);
    published = net->info;
    portEXIT_CRITICAL(&lock);
}

net_status_t network_status(void)
{
    portENTER_CRITICAL(&lock);
    net_status_t result = published;
    portEXIT_CRITICAL(&lock);
    return result;
}

static bool post_command(command_type_t type)
{
    const command_t cmd = { .type = type };
    return requests && xQueueSend(requests, &cmd, 0) == pdTRUE;
}

bool network_begin_setup(void) { return post_command(START_SETUP); }
bool network_cancel_setup(void) { return post_command(STOP_SETUP); }
bool network_reconnect(void) { return post_command(RECONNECT); }

static void portal_get_scan(portal_scan_t *result)
{
    portENTER_CRITICAL(&lock);
    *result = available;
    portEXIT_CRITICAL(&lock);
}

static bool portal_rescan(void)
{
    net_state_t state = network_status().state;
    return (state == NET_SETUP || state == NET_SETUP_FAILED) && post_command(RESCAN);
}

static void scan_event(void *ctx, esp_event_base_t base, int32_t event, void *data)
{
    (void)ctx; (void)base; (void)event; (void)data;
    atomic_store(&scan_done, true);
}

static void begin_scan(supervisor_t *net)
{
    if (net->trying || net->scanning) return;
    atomic_store(&scan_done, false);
    net->scanning = esp_wifi_scan_start(NULL, false) == ESP_OK;
    net->scan_tick = xTaskGetTickCount();
    portENTER_CRITICAL(&lock);
    available.running = net->scanning;
    portEXIT_CRITICAL(&lock);
}

static void finish_scan(supervisor_t *net, bool timed_out)
{
    portal_scan_t result = {0};
    if (timed_out) {
        esp_wifi_scan_stop();
        esp_wifi_clear_ap_list();
    } else {
        static wifi_ap_record_t records[PORTAL_NETWORK_LIMIT];
        uint16_t count = PORTAL_NETWORK_LIMIT;
        if (esp_wifi_scan_get_ap_records(&count, records) == ESP_OK) {
            for (unsigned i = 0; i < count; ++i) {
                if (!records[i].ssid[0]) continue;
                unsigned j = 0;
                for (; j < result.count; ++j) {
                    if (!strncmp(result.networks[j].name, (const char *)records[i].ssid, 32)) break;
                }
                if (j < result.count) continue;
                portal_network_t *item = &result.networks[result.count++];
                snprintf(item->name, sizeof(item->name), "%.32s", (const char *)records[i].ssid);
                item->rssi = records[i].rssi;
                item->secured = records[i].authmode != WIFI_AUTH_OPEN;
            }
        }
    }
    portENTER_CRITICAL(&lock);
    available = result;
    portEXIT_CRITICAL(&lock);
    net->scanning = false;
}

static void load_saved(supervisor_t *net)
{
    net->saved.version = PROFILES_VERSION;
    if (!net->storage_ready) return;

    saved_networks_t stored;
    size_t size = sizeof(stored);
    if (nvs_get_blob(net->storage, "profiles", &stored, &size) == ESP_OK && size == sizeof(stored) &&
        stored.version == PROFILES_VERSION && stored.count <= SAVED_LIMIT) {
        for (unsigned i = 0; i < stored.count; ++i) {
            network_credentials_t entry = stored.entries[i];
            entry.ssid[sizeof(entry.ssid) - 1] = '\0';
            entry.password[sizeof(entry.password) - 1] = '\0';
            if (entry.ssid[0]) net->saved.entries[net->saved.count++] = entry;
        }
        return;
    }

    network_credentials_t legacy = {0};
    size = sizeof(legacy);
    if (nvs_get_blob(net->storage, "station", &legacy, &size) == ESP_OK && size == sizeof(legacy) && legacy.ssid[0]) {
        legacy.ssid[sizeof(legacy.ssid) - 1] = '\0';
        legacy.password[sizeof(legacy.password) - 1] = '\0';
        net->saved.entries[0] = legacy;
        net->saved.count = 1;
    }
}

static void save_candidate(supervisor_t *net)
{
    saved_networks_t *saved = &net->saved;
    unsigned position = 0;
    while (position < saved->count && strcmp(saved->entries[position].ssid, net->candidate.ssid)) {
        ++position;
    }
    if (position == saved->count) {
        if (saved->count == SAVED_LIMIT) --position;
        else ++saved->count;
    }
    memmove(saved->entries + 1, saved->entries, position * sizeof(saved->entries[0]));
    saved->entries[0] = net->candidate;
    if (!net->storage_ready || nvs_set_blob(net->storage, "profiles", saved, sizeof(*saved)) != ESP_OK ||
        nvs_commit(net->storage) != ESP_OK) {
        ESP_LOGW(TAG, "Network works for this boot; saving credentials failed");
    }
}

static bool portal_submit(const network_credentials_t *credentials)
{
    net_state_t state = network_status().state;
    if (state != NET_SETUP && state != NET_SETUP_FAILED) return false;
    const command_t cmd = { .type = NEW_CREDENTIALS, .credentials = *credentials };
    return xQueueSend(requests, &cmd, 0) == pdTRUE;
}

static void ip_event(void *ctx, esp_event_base_t base, int32_t event, void *data)
{
    (void)ctx;
    atomic_store(&ip_assigned, base == IP_EVENT && event == IP_EVENT_STA_GOT_IP);
    if (base == WIFI_EVENT && event == WIFI_EVENT_STA_DISCONNECTED && data) {
        const wifi_event_sta_disconnected_t *disconnect = data;
        switch (disconnect->reason) {
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
            atomic_store(&join_failure, disconnect->reason);
            break;
        }
    }
}

static bool station_ip(supervisor_t *net)
{
    esp_netif_ip_info_t ip;
    wifi_ap_record_t ap;
    if (!atomic_load(&ip_assigned) || !esp_netif_is_netif_up(net->sta) ||
        esp_netif_get_ip_info(net->sta, &ip) != ESP_OK || ip.ip.addr == 0) return false;
    if (net->trying &&
        (esp_wifi_sta_get_ap_info(&ap) != ESP_OK || strncmp(net->info.ssid, (const char *)ap.ssid, 32))) return false;
    snprintf(net->info.ip, sizeof(net->info.ip), IPSTR, IP2STR(&ip.ip));
    return true;
}

static void begin_join(supervisor_t *net, const network_credentials_t *credentials)
{
    time_sync_update(false);
    esp_wifi_disconnect();
    atomic_store(&ip_assigned, false);
    net->info.ip[0] = '\0';
    snprintf(net->info.ssid, sizeof(net->info.ssid), "%s", credentials ? credentials->ssid : "");
    net->attempt_tick = xTaskGetTickCount();
    if (!credentials) {
        net->trying = false;
        publish(net, NET_NO_NETWORK);
        return;
    }
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, credentials->ssid, strlen(credentials->ssid));
    memcpy(config.sta.password, credentials->password, strlen(credentials->password));
    config.sta.threshold.authmode = credentials->password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    config.sta.pmf_cfg.capable = true;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    atomic_store(&join_failure, 0);
    if (err == ESP_OK) err = esp_wifi_connect();
    net->trying = err == ESP_OK;
    publish(net, net->setup ? (net->trying ? NET_SETUP_TEST : NET_SETUP_FAILED) :
                             (net->trying ? NET_CONNECTING : NET_OFFLINE));
}

static void try_next_saved(supervisor_t *net)
{
    unsigned best = SAVED_LIMIT;
    for (unsigned i = 0; i < net->saved.count; ++i) {
        if ((net->pending & (1U << i)) && (best == SAVED_LIMIT || net->signal[i] > net->signal[best])) {
            best = i;
        }
    }
    if (best != SAVED_LIMIT) {
        net->pending &= ~(1U << best);
        ESP_LOGI(TAG, "Trying saved Wi-Fi profile %u/%u", best + 1, net->saved.count);
        begin_join(net, &net->saved.entries[best]);
    } else {
        net->info.ssid[0] = '\0';
        publish(net, NET_OFFLINE);
    }
}

static void start_saved_pass(supervisor_t *net)
{
    if (net->scanning) return;
    if (!net->saved.count) {
        begin_join(net, NULL);
        return;
    }
    net->pending = (1U << net->saved.count) - 1;
    for (unsigned i = 0; i < net->saved.count; ++i) net->signal[i] = INT_MIN;
    if (net->saved.count > 1) {
        time_sync_update(false);
        esp_wifi_disconnect();
        atomic_store(&ip_assigned, false);
        net->trying = false;
        net->info.ssid[0] = net->info.ip[0] = '\0';
        atomic_store(&scan_done, false);
        if (esp_wifi_scan_start(NULL, false) == ESP_OK) {
            net->scanning = true;
            net->scan_tick = xTaskGetTickCount();
            publish(net, NET_CONNECTING);
            return;
        }
    }
    try_next_saved(net);
}

static void finish_saved_scan(supervisor_t *net, bool timed_out)
{
    if (timed_out) {
        esp_wifi_scan_stop();
    } else {
        uint16_t count = 0;
        esp_wifi_scan_get_ap_num(&count);
        for (unsigned n = 0; n < count; ++n) {
            wifi_ap_record_t ap;
            if (esp_wifi_scan_get_ap_record(&ap) != ESP_OK) break;
            for (unsigned i = 0; i < net->saved.count; ++i) {
                const network_credentials_t *entry = &net->saved.entries[i];
                bool personal = ap.authmode == WIFI_AUTH_WPA2_PSK || ap.authmode == WIFI_AUTH_WPA_WPA2_PSK ||
                                ap.authmode == WIFI_AUTH_WPA3_PSK || ap.authmode == WIFI_AUTH_WPA2_WPA3_PSK;
                bool compatible = entry->password[0] ? personal : ap.authmode == WIFI_AUTH_OPEN;
                if (compatible && !strncmp(entry->ssid, (const char *)ap.ssid, 32) && ap.rssi > net->signal[i]) {
                    net->signal[i] = ap.rssi;
                }
            }
        }
    }
    esp_wifi_clear_ap_list();
    net->scanning = false;
    try_next_saved(net);
}

static void close_setup(supervisor_t *net)
{
    if (net->scanning) finish_scan(net, true);
    portal_dns_close(net->dns);
    net->dns = -1;
    if (net->portal) {
        httpd_stop(net->portal);
        net->portal = NULL;
    }
    net->setup = false;
    net->info.access_point[0] = '\0';
    net->info.setup_key[0] = '\0';
    esp_wifi_set_mode(WIFI_MODE_STA);
}

static void open_setup(supervisor_t *net)
{
    if (net->setup) return;
    if (net->scanning) finish_scan(net, true);
    net->pending = 0;
    time_sync_update(false);
    uint8_t random[8];
    uint8_t mac[6];
    if (esp_wifi_get_mac(WIFI_IF_STA, mac) != ESP_OK) {
        publish(net, NET_ERROR);
        return;
    }
    snprintf(net->info.access_point, sizeof(net->info.access_point), "OLIGHKER-%02X%02X", mac[4], mac[5]);
    snprintf(net->info.setup_key, sizeof(net->info.setup_key), "%s", "88888888");
    esp_fill_random(random, sizeof(random));
    for (unsigned i = 0; i < sizeof(random); ++i) snprintf(net->token + i * 2, 3, "%02x", random[i]);

    wifi_config_t ap = {0};
    memcpy(ap.ap.ssid, net->info.access_point, strlen(net->info.access_point));
    memcpy(ap.ap.password, net->info.setup_key, strlen(net->info.setup_key));
    ap.ap.channel = 1;
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 1;
    net->trying = false;
    net->info.ip[0] = '\0';
    net->info.ssid[0] = '\0';
    atomic_store(&ip_assigned, false);
    esp_wifi_stop();
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err == ESP_OK) {
        TickType_t start = xTaskGetTickCount();
        while (!esp_netif_is_netif_up(net->ap) && xTaskGetTickCount() - start < pdMS_TO_TICKS(2000)) {
            vTaskDelay(pdMS_TO_TICKS(25));
        }
        if (!esp_netif_is_netif_up(net->ap)) err = ESP_ERR_TIMEOUT;
    }
    if (err == ESP_OK) err = esp_netif_get_netif_impl_name(net->ap, net->portal_interface.ifr_name);
    if (err == ESP_OK) {
        net->dns = portal_dns_open(&net->portal_interface);
        if (net->dns >= 0) {
            esp_netif_dns_info_t dns = { .ip.type = ESP_IPADDR_TYPE_V4 };
            esp_netif_set_ip4_addr(&dns.ip.u_addr.ip4, 192, 168, 4, 1);
            uint8_t offer_dns = 1;
            esp_netif_dhcps_stop(net->ap);
            esp_netif_set_dns_info(net->ap, ESP_NETIF_DNS_MAIN, &dns);
            esp_netif_dhcps_option(net->ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER, &offer_dns, sizeof(offer_dns));
            esp_netif_dhcps_start(net->ap);
        } else {
            ESP_LOGW(TAG, "Captive DNS unavailable; open gateway manually");
        }
        err = setup_portal_start(&net->portal, &net->portal_interface, net->token, portal_submit, portal_get_scan, portal_rescan);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Setup AP failed: %s", esp_err_to_name(err));
        close_setup(net);
        esp_wifi_start();
        start_saved_pass(net);
        if (!net->saved.count) publish(net, NET_ERROR);
        return;
    }
    net->setup = true;
    net->setup_tick = xTaskGetTickCount();
    portENTER_CRITICAL(&lock);
    available = (portal_scan_t){0};
    portEXIT_CRITICAL(&lock);
    begin_scan(net);
    publish(net, NET_SETUP);
}

static void online(supervisor_t *net)
{
    if (net->setup) {
        save_candidate(net);
        close_setup(net);
        memset(&net->candidate, 0, sizeof(net->candidate));
    }
    esp_netif_dns_info_t dns = {0};
    if (esp_netif_get_dns_info(net->sta, ESP_NETIF_DNS_MAIN, &dns) != ESP_OK ||
        (dns.ip.type == ESP_IPADDR_TYPE_V4 && dns.ip.u_addr.ip4.addr == 0)) {
        dns.ip.type = ESP_IPADDR_TYPE_V4;
        esp_netif_set_ip4_addr(&dns.ip.u_addr.ip4, 223, 5, 5, 5);
        if (esp_netif_set_dns_info(net->sta, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK) {
            ESP_LOGI(TAG, "DHCP supplied no DNS; using fallback resolver");
        }
    }
    net->trying = false;
    net->pending = 0;
    publish(net, NET_ONLINE);
}

static void run(supervisor_t *net)
{
    TickType_t now = xTaskGetTickCount();
    if (net->setup) portal_dns_poll(net->dns);
    if (net->scanning) {
        bool done = atomic_exchange(&scan_done, false);
        if (done || now - net->scan_tick >= pdMS_TO_TICKS(10000)) {
            if (net->setup) finish_scan(net, !done);
            else finish_saved_scan(net, !done);
            now = xTaskGetTickCount();
        }
    }
    unsigned failure = net->trying ? atomic_exchange(&join_failure, 0) : 0;
    if (net->trying && station_ip(net)) {
        online(net);
    } else if (net->setup && now - net->setup_tick >= pdMS_TO_TICKS(SETUP_MS)) {
        close_setup(net);
        start_saved_pass(net);
    } else if (net->trying && (failure || now - net->attempt_tick >= pdMS_TO_TICKS(JOIN_MS))) {
        if (failure) ESP_LOGI(TAG, "Wi-Fi join failed, reason %u", failure);
        else ESP_LOGI(TAG, "Wi-Fi join timed out before obtaining an IP address");
        esp_wifi_disconnect();
        net->trying = false;
        net->attempt_tick = now;
        if (net->setup) publish(net, NET_SETUP_FAILED);
        else try_next_saved(net);
    } else if (net->info.state == NET_ONLINE && !station_ip(net)) {
        net->info.ip[0] = '\0';
        net->attempt_tick = now;
        publish(net, NET_OFFLINE);
    } else if (net->info.state == NET_OFFLINE) {
        if (net->pending) try_next_saved(net);
        else if (now - net->attempt_tick >= pdMS_TO_TICKS(RETRY_MS)) start_saved_pass(net);
    }
    time_sync_update(net->info.state == NET_ONLINE);
}

static esp_err_t init_wifi(supervisor_t *net)
{
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) err = esp_event_loop_create_default();
    if (err != ESP_OK) return err;
    net->sta = esp_netif_create_default_wifi_sta();
    net->ap = esp_netif_create_default_wifi_ap();
    if (!net->sta || !net->ap) return ESP_FAIL;
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = false;
    err = esp_wifi_init(&config);
    if (err == ESP_OK) err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_event, NULL);
    if (err == ESP_OK) err = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, ip_event, NULL);
    if (err == ESP_OK) err = esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_SCAN_DONE, scan_event, NULL);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) err = esp_wifi_start();
    return err;
}

static void supervise(void *unused)
{
    (void)unused;
    supervisor_t net = { .dns = -1 };
    esp_err_t err = init_wifi(&net);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi init failed: %s", esp_err_to_name(err));
        publish(&net, NET_ERROR);
        vTaskDelete(NULL);
        return;
    }
    net.storage_ready = nvs_open("network", NVS_READWRITE, &net.storage) == ESP_OK;
    load_saved(&net);
    start_saved_pass(&net);
    for (;;) {
        command_t command;
        if (xQueueReceive(requests, &command, pdMS_TO_TICKS(net.setup ? 35 : 250)) == pdTRUE) {
            switch (command.type) {
            case START_SETUP: open_setup(&net); break;
            case STOP_SETUP:
                if (net.setup) {
                    close_setup(&net);
                    start_saved_pass(&net);
                }
                break;
            case RECONNECT:
                if (!net.setup) start_saved_pass(&net);
                break;
            case NEW_CREDENTIALS:
                if (net.setup && !net.trying) {
                    if (net.scanning) finish_scan(&net, true);
                    net.candidate = command.credentials;
                    begin_join(&net, &net.candidate);
                }
                break;
            case RESCAN: if (net.setup) begin_scan(&net); break;
            }
        }
        run(&net);
    }
}

void network_service_start(void)
{
    requests = xQueueCreate(4, sizeof(command_t));
    if (!requests || xTaskCreate(supervise, "network", 6144, NULL, 4, NULL) != pdPASS) {
        if (requests) vQueueDelete(requests);
        requests = NULL;
        static supervisor_t error;
        publish(&error, NET_ERROR);
    }
}
