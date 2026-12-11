#include "system_settings.h"
#include <stdlib.h>
#include <sys/time.h>
#include "esp_log.h"
#include "nvs_flash.h"

typedef struct { const char *name; uint8_t initial, max; } setting_spec_t;
// POSIX rule tails derived from IANA tzdata 2026f. Keep the first three persisted IDs stable.
static const struct { const char *name, *rule; } zones[] = {
    {"China / Shanghai", "CST-8"}, {"Universal / UTC", "UTC0"}, {"UTC-05 / Fixed", "EST5"},
    {"United States / New York", "EST5EDT,M3.2.0,M11.1.0"},
    {"United States / Chicago", "CST6CDT,M3.2.0,M11.1.0"},
    {"United States / Denver", "MST7MDT,M3.2.0,M11.1.0"},
    {"United States / Los Angeles", "PST8PDT,M3.2.0,M11.1.0"},
    {"United States / Phoenix", "MST7"}, {"United States / Honolulu", "HST10"},
    {"United States / Anchorage", "AKST9AKDT,M3.2.0,M11.1.0"},
    {"Canada / Toronto", "EST5EDT,M3.2.0,M11.1.0"}, {"Canada / Vancouver", "MST7"},
    {"Canada / St. John's", "NST3:30NDT,M3.2.0,M11.1.0"}, {"Mexico / Mexico City", "CST6"},
    {"Brazil / Sao Paulo", "BRT3"}, {"Argentina / Buenos Aires", "ART3"},
    {"United Kingdom / London", "GMT0BST,M3.5.0/1,M10.5.0"},
    {"France / Paris", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Germany / Berlin", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Spain / Madrid", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Italy / Rome", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Netherlands / Amsterdam", "CET-1CEST,M3.5.0,M10.5.0/3"}, {"Poland / Warsaw", "CET-1CEST,M3.5.0,M10.5.0/3"},
    {"Finland / Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"}, {"Russia / Moscow", "MSK-3"},
    {"UAE / Dubai", "GST-4"}, {"Saudi Arabia / Riyadh", "AST-3"}, {"India / Kolkata", "IST-5:30"},
    {"Nepal / Kathmandu", "NPT-5:45"}, {"Thailand / Bangkok", "ICT-7"}, {"Indonesia / Jakarta", "WIB-7"},
    {"Singapore", "SGT-8"}, {"Japan / Tokyo", "JST-9"}, {"South Korea / Seoul", "KST-9"},
    {"Australia / Perth", "AWST-8"}, {"Australia / Brisbane", "AEST-10"},
    {"Australia / Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
    {"Australia / Adelaide", "ACST-9:30ACDT,M10.1.0,M4.1.0/3"},
    {"New Zealand / Auckland", "NZST-12NZDT,M9.5.0,M4.1.0/3"},
    {"South Africa / Johannesburg", "SAST-2"}, {"Kenya / Nairobi", "EAT-3"},
};
enum { ZONE_COUNT = sizeof(zones) / sizeof(zones[0]) };
static const setting_spec_t specs[SETTING_COUNT] = {
    [SETTING_BRIGHTNESS] = {"brightness", 4, 4}, [SETTING_THEME] = {"theme", 0, 1},
    [SETTING_LANGUAGE] = {"language", 0, 1}, [SETTING_CLOCK_FACE] = {"clock_face", 0, 2},
    [SETTING_ZONE] = {"zone", 0, ZONE_COUNT - 1}, [SETTING_TIMEOUT] = {"timeout", 0, 3},
    [SETTING_WEATHER_CITY] = {"weather_city", 0, UINT8_MAX},
};
static uint8_t values[SETTING_COUNT];
static nvs_handle_t preferences;
static bool storage_ready;

static void apply_zone(void)
{
    setenv("TZ", zones[values[SETTING_ZONE]].rule, 1);
    tzset();
}

unsigned system_zone_count(void) { return ZONE_COUNT; }

const char *system_zone_name(unsigned index)
{
    return index < ZONE_COUNT ? zones[index].name : "UTC";
}

void system_settings_start(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_OK) {
        err = nvs_open("desktop", NVS_READWRITE, &preferences);
    }
    storage_ready = err == ESP_OK;
    if (!storage_ready) {
        ESP_LOGW("settings", "NVS unavailable: %s", esp_err_to_name(err));
    }
    for (unsigned i = 0; i < SETTING_COUNT; ++i) {
        uint8_t value;
        values[i] = storage_ready && nvs_get_u8(preferences, specs[i].name, &value) == ESP_OK &&
                    value <= specs[i].max ? value : specs[i].initial;
    }
    apply_zone();
}

uint8_t system_setting_get(setting_key_t key)
{
    return values[key];
}

bool system_setting_set(setting_key_t key, uint8_t value)
{
    if ((unsigned)key >= SETTING_COUNT || value > specs[key].max) {
        return false;
    }
    if (key == SETTING_LANGUAGE || key == SETTING_WEATHER_CITY) {
        esp_err_t err = storage_ready ? nvs_set_u8(preferences, specs[key].name, value) : ESP_ERR_INVALID_STATE;
        if (err == ESP_OK) err = nvs_commit(preferences);
        if (err != ESP_OK) {
            ESP_LOGW("settings", "Cannot save %s: %s", specs[key].name, esp_err_to_name(err));
            return false;
        }
        values[key] = value;
        return true;
    }
    if (values[key] == value) return true;
    values[key] = value;
    if (key == SETTING_ZONE) {
        apply_zone();
    }
    return storage_ready && nvs_set_u8(preferences, specs[key].name, value) == ESP_OK &&
           nvs_commit(preferences) == ESP_OK;
}

unsigned system_brightness(void)
{
    return system_brightness_for_level(values[SETTING_BRIGHTNESS]);
}

unsigned system_brightness_for_level(unsigned level)
{
    static const unsigned levels[] = {10, 25, 50, 75, 100};
    return levels[level < sizeof(levels) / sizeof(levels[0]) ? level : 4];
}

unsigned system_screen_timeout(void)
{
    static const unsigned seconds[] = {0, 30, 60, 120};
    return seconds[values[SETTING_TIMEOUT]];
}

bool system_clock_valid(time_t now)
{
    return now >= 1577836800; // 2020-01-01 UTC; cold boot starts at the Unix epoch.
}

bool system_clock_set_local(struct tm *value)
{
    value->tm_isdst = -1;
    time_t timestamp = mktime(value);
    if (!system_clock_valid(timestamp)) {
        return false;
    }
    const struct timeval clock = { .tv_sec = timestamp };
    return settimeofday(&clock, NULL) == 0;
}
