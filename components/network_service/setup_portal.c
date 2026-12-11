#include "setup_portal.h"
#include "lwip/sockets.h"
#include <stdio.h>
#include <string.h>

static const char *session_token;
static bool (*submit_credentials)(const network_credentials_t *);
static void (*scan_snapshot)(portal_scan_t *);
static bool (*start_scan)(void);
extern const char portal_html[] asm("_binary_portal_html_start");
extern const char portal_js[] asm("_binary_portal_js_start");

static bool from_setup_interface(httpd_req_t *req)
{
    struct sockaddr_storage addr;
    socklen_t len = sizeof(addr);
    uint32_t ap = inet_addr("192.168.4.1");
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *)&addr, &len) != 0) return false;
    if (addr.ss_family == AF_INET) {
        return ((const struct sockaddr_in *)&addr)->sin_addr.s_addr == ap;
    }
#if CONFIG_LWIP_IPV6
    if (addr.ss_family == AF_INET6) {
        const struct in6_addr *mapped = &((const struct sockaddr_in6 *)&addr)->sin6_addr;
        return IN6_IS_ADDR_V4MAPPED(mapped) && memcmp(&mapped->s6_addr[12], &ap, sizeof(ap)) == 0;
    }
#endif
    return false;
}

static bool local_host(httpd_req_t *req)
{
    char host[30];
    return httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK &&
           (!strcmp(host, "192.168.4.1") || !strcmp(host, "192.168.4.1:80"));
}

static esp_err_t redirect_to_portal(httpd_req_t *req, httpd_err_code_t error)
{
    (void)error;
    if (!from_setup_interface(req)) return ESP_FAIL;
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "Open the OLIGHKER Wi-Fi setup page.");
}

static esp_err_t send_page(httpd_req_t *req)
{
    if (!from_setup_interface(req)) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
    }
    if (!local_host(req)) return redirect_to_portal(req, HTTPD_404_NOT_FOUND);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Content-Security-Policy", "default-src 'none'; script-src 'self'; connect-src 'self'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, portal_html);
}

static esp_err_t send_script(httpd_req_t *req)
{
    if (!from_setup_interface(req) || !local_host(req)) return ESP_FAIL;
    httpd_resp_set_type(req, "text/javascript; charset=utf-8");
    return httpd_resp_sendstr(req, portal_js);
}

static void escape_ssid(char output[193], const char *input)
{
    char *out = output;
    for (unsigned i = 0; i < 32 && input[i]; ++i) {
        unsigned char ch = input[i];
        if (ch == '"' || ch == '\\') { *out++ = '\\'; *out++ = ch; }
        else if (ch < 32) { snprintf(out, 7, "\\u%04x", ch); out += 6; }
        else { *out++ = ch; }
    }
    *out = '\0';
}

static esp_err_t send_networks(httpd_req_t *req)
{
    if (!from_setup_interface(req) || !local_host(req)) return ESP_FAIL;
    portal_scan_t snapshot;
    scan_snapshot(&snapshot);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_type(req, "application/json; charset=utf-8");
    char chunk[256];
    snprintf(chunk, sizeof(chunk), "{\"token\":\"%s\",\"busy\":%s,\"networks\":[", session_token,
             snapshot.running ? "true" : "false");
    if (httpd_resp_sendstr_chunk(req, chunk) != ESP_OK) return ESP_FAIL;
    for (unsigned i = 0; i < snapshot.count; ++i) {
        char name[193];
        const portal_network_t *network = &snapshot.networks[i];
        escape_ssid(name, network->name);
        snprintf(chunk, sizeof(chunk), "%s{\"ssid\":\"%s\",\"rssi\":%d,\"secured\":%s}",
                 i ? "," : "", name, network->rssi, network->secured ? "true" : "false");
        if (httpd_resp_sendstr_chunk(req, chunk) != ESP_OK) return ESP_FAIL;
    }
    if (httpd_resp_sendstr_chunk(req, "]}") != ESP_OK) return ESP_FAIL;
    return httpd_resp_sendstr_chunk(req, NULL);
}

static esp_err_t trigger_scan(httpd_req_t *req)
{
    char token[17];
    if (!from_setup_interface(req) || !local_host(req) ||
        httpd_req_get_hdr_value_str(req, "X-Setup-Token", token, sizeof(token)) != ESP_OK || strcmp(token, session_token)) {
        return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Forbidden");
    }
    if (!start_scan()) httpd_resp_set_status(req, "503 Service Unavailable");
    return httpd_resp_sendstr(req, "Scan requested");
}

static int hex_digit(unsigned char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static bool decode_value(const char *value, char *out, size_t capacity)
{
    size_t used = 0;
    while (*value) {
        unsigned char ch = *value++;
        if (ch == '+') {
            ch = ' ';
        } else if (ch == '%') {
            if (value[0] == '\0' || value[1] == '\0') return false;
            int high = hex_digit(value[0]);
            int low = hex_digit(value[1]);
            if (high < 0 || low < 0) return false;
            ch = high * 16 + low;
            value += 2;
        }
        if (ch < 32 || ch == 127 || used + 1 >= capacity) return false;
        out[used++] = ch;
    }
    out[used] = '\0';
    return true;
}

static bool parse_form(char *body, network_credentials_t *credentials)
{
    char token[17] = {0};
    unsigned fields = 0;
    char *next = NULL;
    for (char *part = strtok_r(body, "&", &next); part; part = strtok_r(NULL, "&", &next)) {
        char *value = strchr(part, '=');
        if (!value) return false;
        *value++ = '\0';
        if (!strcmp(part, "token") && !(fields & 1) && decode_value(value, token, sizeof(token))) fields |= 1;
        else if (!strcmp(part, "ssid") && !(fields & 2) && decode_value(value, credentials->ssid, sizeof(credentials->ssid))) fields |= 2;
        else if (!strcmp(part, "pw") && !(fields & 4) && decode_value(value, credentials->password, sizeof(credentials->password))) fields |= 4;
        else return false;
    }
    size_t password_len = strlen(credentials->password);
    return fields == 7 && strcmp(token, session_token) == 0 && credentials->ssid[0] &&
           (!password_len || password_len >= 8);
}

static esp_err_t receive_credentials(httpd_req_t *req)
{
    if (!from_setup_interface(req) || !local_host(req)) {
        return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "Not found");
    }
    char type[64];
    char body[360];
    if (!req->content_len || req->content_len >= sizeof(body) ||
        httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strcmp(type, "application/x-www-form-urlencoded") != 0) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid form");
    }
    size_t read = 0;
    while (read < req->content_len) {
        int received = httpd_req_recv(req, body + read, req->content_len - read);
        if (received <= 0) return ESP_FAIL;
        read += received;
    }
    body[read] = '\0';
    network_credentials_t credentials = {0};
    if (memchr(body, '\0', read) || !parse_form(body, &credentials)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Check network name and password, then go back and retry.");
    }
    if (!submit_credentials(&credentials)) {
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        return httpd_resp_sendstr(req, "Wait a moment and retry.");
    }
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, "Testing connection. Check the OLIGHKER screen for the result.");
}

esp_err_t setup_portal_start(httpd_handle_t *server, struct ifreq *interface, const char *token,
                             bool (*submit)(const network_credentials_t *),
                             void (*get_scan)(portal_scan_t *), bool (*request_scan)(void))
{
    session_token = token;
    submit_credentials = submit;
    scan_snapshot = get_scan;
    start_scan = request_scan;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_open_sockets = 3;
    config.recv_wait_timeout = 5;
    config.lru_purge_enable = true;
    config.if_name = interface;
    esp_err_t err = httpd_start(server, &config);
    if (err != ESP_OK) return err;
    const httpd_uri_t routes[] = {
        { .uri = "/", .method = HTTP_GET, .handler = send_page },
        { .uri = "/portal.js", .method = HTTP_GET, .handler = send_script },
        { .uri = "/networks", .method = HTTP_GET, .handler = send_networks },
        { .uri = "/scan", .method = HTTP_POST, .handler = trigger_scan },
        { .uri = "/connect", .method = HTTP_POST, .handler = receive_credentials },
    };
    for (unsigned i = 0; err == ESP_OK && i < sizeof(routes) / sizeof(routes[0]); ++i) {
        err = httpd_register_uri_handler(*server, &routes[i]);
    }
    if (err == ESP_OK) err = httpd_register_err_handler(*server, HTTPD_404_NOT_FOUND, redirect_to_portal);
    if (err != ESP_OK) {
        httpd_stop(*server);
        *server = NULL;
    }
    return err;
}
