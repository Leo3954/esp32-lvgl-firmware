#include "oled_weather.h"
#include "sdkconfig.h"
#include "system_settings.h"
#include "weather_service.h"
#include <stdio.h>
#include <string.h>

static enum { FORECAST, OPTIONS, CITIES } view;
static unsigned city, choice, day;
static uint32_t last_request;
static bool manual_pending, refresh_due, choose_refresh, save_failed;

static unsigned browse(unsigned index, unsigned count, board_button_t key)
{
    return (index + (key == BOARD_BUTTON_PREVIOUS ? count - 1 : 1)) % count;
}

static bool can_fetch(bool online, bool clock_valid)
{
#if CONFIG_MBEDTLS_HAVE_TIME_DATE
    return online && clock_valid;
#else
    (void)clock_valid;
    return online;
#endif
}

void oled_weather_open(void)
{
    city = system_setting_get(SETTING_WEATHER_CITY);
    if (city >= weather_city_count()) city = 0;
    day = 0;
    view = FORECAST;
    refresh_due = true;
    manual_pending = false;
}

bool oled_weather_back(void)
{
    if (view == FORECAST) return false;
    view = view == CITIES ? OPTIONS : FORECAST;
    save_failed = false;
    return true;
}

void oled_weather_button(board_button_t key)
{
    bool select = key == BOARD_BUTTON_SELECT;
    switch (view) {
    case FORECAST:
        if (select) {
            view = OPTIONS;
            choose_refresh = false;
        } else day = browse(day, WEATHER_DAYS + 1, key);
        break;
    case OPTIONS:
        if (!select) choose_refresh = !choose_refresh;
        else if (choose_refresh) {
            manual_pending = true;
            refresh_due = true;
            view = FORECAST;
        } else {
            choice = city;
            save_failed = false;
            view = CITIES;
        }
        break;
    case CITIES:
        if (!select) {
            choice = browse(choice, weather_city_count(), key);
            save_failed = false;
        } else if (system_setting_set(SETTING_WEATHER_CITY, choice)) {
            city = choice;
            day = 0;
            manual_pending = false;
            refresh_due = true;
            view = FORECAST;
        } else save_failed = true;
        break;
    }
}

void oled_weather_tick(uint32_t now, bool online, bool clock_valid)
{
    if (!can_fetch(online, clock_valid)) {
        refresh_due = true;
        return;
    }
    if (refresh_due || now - last_request >= 1000) {
        last_request = now;
        refresh_due = false;
        weather_request(city, manual_pending);
        manual_pending = false;
    }
}

static oled_sky_t weather_sky(int code)
{
    if (code == 0) return OLED_SKY_CLEAR;
    if (code == 1 || code == 2) return OLED_SKY_PARTLY_CLOUDY;
    if (code == 3) return OLED_SKY_CLOUDY;
    if (code == 45 || code == 48) return OLED_SKY_FOG;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return OLED_SKY_SNOW;
    if (code >= 95) return OLED_SKY_THUNDER;
    if (code >= 51) return OLED_SKY_RAIN;
    return OLED_SKY_NONE;
}

oled_sky_t oled_weather_text(oled_app_text_t *text, bool online, bool clock_valid)
{
    if (view == CITIES) {
        strcpy(text->title, "Select city");
        snprintf(text->primary, sizeof(text->primary), "%s", weather_city_name(choice));
        snprintf(text->detail, sizeof(text->detail), "%u / %u", choice + 1, weather_city_count());
        strcpy(text->hint, save_failed ? "Save failed" : "BOOT: Save");
        return OLED_SKY_NONE;
    }
    if (view == OPTIONS) {
        strcpy(text->title, "Weather options");
        snprintf(text->primary, sizeof(text->primary), "%c Change city", choose_refresh ? ' ' : '>');
        snprintf(text->detail, sizeof(text->detail), "%c Refresh", choose_refresh ? '>' : ' ');
        strcpy(text->hint, "BOOT: Select");
        return OLED_SKY_NONE;
    }

    weather_forecast_t forecast = weather_forecast(city);
    snprintf(text->title, sizeof(text->title), "%s", weather_city_name(city));
    strcpy(text->hint, forecast.has_data ? "VOL: Day / BOOT" : "BOOT: Options");
    if (!forecast.has_data) {
        strcpy(text->primary, "Weather");
        const char *status = !online ? "Connect Wi-Fi" : !can_fetch(online, clock_valid) ? "Syncing clock" :
                             forecast.busy ? "Updating..." : forecast.failed ? "Retrying..." : "Waiting for data";
        strcpy(text->detail, status);
        return OLED_SKY_NONE;
    } else if (!day) {
        if (!can_fetch(online, clock_valid) || forecast.failed) {
            strcpy(text->hint, "Saved / BOOT");
        }
        snprintf(text->primary, sizeof(text->primary), "%d°C", forecast.temperature);
        snprintf(text->detail, sizeof(text->detail), "%s", weather_description(forecast.code));
        return weather_sky(forecast.code);
    } else {
        const weather_day_t *entry = &forecast.days[day - 1];
        if (entry->rain < 0) snprintf(text->title, sizeof(text->title), "Forecast %s", entry->date + 5);
        else snprintf(text->title, sizeof(text->title), "%s Rain %d%%", entry->date + 5, entry->rain);
        snprintf(text->primary, sizeof(text->primary), "%d/%d°C", entry->low, entry->high);
        snprintf(text->detail, sizeof(text->detail), "%s", weather_description(entry->code));
        return weather_sky(entry->code);
    }
}
