#include "weather_service.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *name, *lat, *lon;
} cities[] = {
    {"Shanghai", "31.23", "121.47"}, {"Beijing", "39.90", "116.41"}, {"Shenzhen", "22.54", "114.06"},
    {"Hong Kong", "22.32", "114.17"}, {"Taipei", "25.03", "121.57"}, {"Tokyo", "35.68", "139.69"},
    {"Seoul", "37.57", "126.98"}, {"Singapore", "1.35", "103.82"}, {"Bangkok", "13.76", "100.50"},
    {"New Delhi", "28.61", "77.21"}, {"Dubai", "25.20", "55.27"}, {"London", "51.51", "-0.13"},
    {"Paris", "48.86", "2.35"}, {"Berlin", "52.52", "13.41"}, {"New York", "40.71", "-74.01"},
    {"Los Angeles", "34.05", "-118.24"}, {"Toronto", "43.65", "-79.38"}, {"Vancouver", "49.28", "-123.12"},
    {"Sydney", "-33.87", "151.21"}, {"Auckland", "-36.85", "174.76"}, {"Sao Paulo", "-23.55", "-46.63"},
    {"Johannesburg", "-26.20", "28.05"},
};
enum { CITY_COUNT = sizeof(cities) / sizeof(cities[0]), MAX_RESPONSE = 4096 };
static struct {
    weather_forecast_t result;
    int64_t last_attempt, last_success;
} cache[CITY_COUNT];
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static bool worker_active;

unsigned weather_city_count(void) { return CITY_COUNT; }
const char *weather_city_name(unsigned city) { return city < CITY_COUNT ? cities[city].name : ""; }

const char *weather_description(int code)
{
    if (code == 0) return "Clear";
    if (code == 1 || code == 2) return "Partly cloudy";
    if (code == 3) return "Overcast";
    if (code == 45 || code == 48) return "Fog";
    if (code >= 51 && code <= 57) return "Drizzle";
    if (code >= 61 && code <= 67) return "Rain";
    if (code >= 71 && code <= 77) return "Snow";
    if (code >= 80 && code <= 82) return "Showers";
    if (code == 85 || code == 86) return "Snow showers";
    if (code >= 95) return "Thunder";
    return "Unknown";
}

typedef struct {
    char bytes[MAX_RESPONSE];
    size_t used;
    bool oversized;
} response_t;

static esp_err_t receive_data(esp_http_client_event_t *event)
{
    if (event->event_id == HTTP_EVENT_ON_DATA) {
        response_t *response = event->user_data;
        if (response->oversized || (size_t)event->data_len >= sizeof(response->bytes) - response->used) {
            response->oversized = true;
            return ESP_ERR_INVALID_SIZE;
        }
        memcpy(response->bytes + response->used, event->data, event->data_len);
        response->used += event->data_len;
        response->bytes[response->used] = '\0';
    }
    return ESP_OK;
}

static bool number(const cJSON *node, int lower, int upper, int *value)
{
    if (!cJSON_IsNumber(node) || !isfinite(node->valuedouble) ||
        node->valuedouble < lower || node->valuedouble > upper) return false;
    *value = (int)lround(node->valuedouble);
    return true;
}

static bool decode(const response_t *response, weather_forecast_t *forecast)
{
    cJSON *json = cJSON_ParseWithLengthOpts(response->bytes, response->used + 1, NULL, true);
    if (!json) return false;
    const cJSON *current = cJSON_GetObjectItemCaseSensitive(json, "current");
    const cJSON *daily = cJSON_GetObjectItemCaseSensitive(json, "daily");
    const cJSON *dates = cJSON_GetObjectItemCaseSensitive(daily, "time");
    const cJSON *codes = cJSON_GetObjectItemCaseSensitive(daily, "weather_code");
    const cJSON *low = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min");
    const cJSON *high = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max");
    const cJSON *rain = cJSON_GetObjectItemCaseSensitive(daily, "precipitation_probability_max");
    bool ok = number(cJSON_GetObjectItemCaseSensitive(current, "temperature_2m"), -100, 75, &forecast->temperature) &&
              number(cJSON_GetObjectItemCaseSensitive(current, "weather_code"), 0, 99, &forecast->code);
    for (int i = 0; i < WEATHER_DAYS && ok; ++i) {
        weather_day_t *day = &forecast->days[i];
        const char *date = cJSON_GetStringValue(cJSON_GetArrayItem(dates, i));
        ok = date && strlen(date) == 10 && strspn(date, "0123456789-") == 10 && date[4] == '-' && date[7] == '-';
        ok = ok && number(cJSON_GetArrayItem(codes, i), 0, 99, &day->code) &&
             number(cJSON_GetArrayItem(low, i), -100, 75, &day->low) &&
             number(cJSON_GetArrayItem(high, i), -100, 75, &day->high) && day->low <= day->high;
        if (ok) memcpy(day->date, date, sizeof(day->date));
        if (!number(cJSON_GetArrayItem(rain, i), 0, 100, &day->rain)) day->rain = -1;
    }
    cJSON_Delete(json);
    return ok;
}

static bool fetch(unsigned city, weather_forecast_t *forecast)
{
    response_t *response = calloc(1, sizeof(*response));
    if (!response) return false;
    char url[sizeof(WEATHER_FORECAST_URL) + 320];
    snprintf(url, sizeof(url), WEATHER_FORECAST_URL "?latitude=%s&longitude=%s"
             "&current=temperature_2m,weather_code"
             "&daily=weather_code,temperature_2m_min,temperature_2m_max,precipitation_probability_max"
             "&forecast_days=3&timezone=auto", cities[city].lat, cities[city].lon);
    const esp_http_client_config_t config = {
        .url = url, .timeout_ms = 4500, .disable_auto_redirect = true,
        .event_handler = receive_data, .user_data = response, .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    bool ok = false;
    if (http) {
        esp_http_client_set_header(http, "Accept", "application/json");
        esp_err_t err = esp_http_client_perform(http);
        int status = esp_http_client_get_status_code(http);
        if (err == ESP_OK && status == 200 &&
            !response->oversized && esp_http_client_is_complete_data_received(http)) {
            ok = decode(response, forecast);
        }
        if (!ok) ESP_LOGW("weather", "Forecast for %s failed: %s, HTTP %d", cities[city].name, esp_err_to_name(err), status);
        else ESP_LOGI("weather", "Forecast updated for %s", cities[city].name);
        esp_http_client_cleanup(http);
    }
    free(response);
    return ok;
}

static void worker(void *argument)
{
    unsigned city = (unsigned)(uintptr_t)argument;
    weather_forecast_t next = {0};
    bool ok = fetch(city, &next);
    portENTER_CRITICAL(&lock);
    if (ok) {
        next.has_data = true;
        next.revision = cache[city].result.revision;
        cache[city].result = next;
        cache[city].last_success = esp_timer_get_time();
    }
    cache[city].result.failed = !ok;
    cache[city].result.busy = false;
    ++cache[city].result.revision;
    worker_active = false;
    portEXIT_CRITICAL(&lock);
    vTaskDelete(NULL);
}

void weather_request(unsigned city, bool manual)
{
    if (city >= CITY_COUNT) return;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    int64_t retry_delay = manual ? 8000000LL : 20000000LL;
    bool recent_attempt = cache[city].last_attempt && now - cache[city].last_attempt < retry_delay;
    bool fresh = cache[city].last_success && now - cache[city].last_success < 1800000000LL;
    if (worker_active || recent_attempt || (!manual && fresh)) {
        portEXIT_CRITICAL(&lock);
        return;
    }
    worker_active = true;
    cache[city].last_attempt = now;
    cache[city].result.busy = true;
    ++cache[city].result.revision;
    portEXIT_CRITICAL(&lock);
    if (xTaskCreate(worker, "weather", 8192, (void *)(uintptr_t)city, 3, NULL) != pdPASS) {
        portENTER_CRITICAL(&lock);
        worker_active = false;
        cache[city].result.busy = false;
        cache[city].result.failed = true;
        ++cache[city].result.revision;
        portEXIT_CRITICAL(&lock);
    }
}

weather_forecast_t weather_forecast(unsigned city)
{
    weather_forecast_t result = {0};
    if (city < CITY_COUNT) {
        portENTER_CRITICAL(&lock);
        result = cache[city].result;
        portEXIT_CRITICAL(&lock);
    }
    return result;
}
