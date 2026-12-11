#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

typedef enum {
    SETTING_BRIGHTNESS, SETTING_THEME, SETTING_LANGUAGE, SETTING_CLOCK_FACE, SETTING_ZONE, SETTING_TIMEOUT,
    SETTING_WEATHER_CITY, SETTING_COUNT,
} setting_key_t;

void system_settings_start(void);
uint8_t system_setting_get(setting_key_t key);
bool system_setting_set(setting_key_t key, uint8_t value);
unsigned system_brightness(void);
unsigned system_brightness_for_level(unsigned level);
unsigned system_screen_timeout(void);
bool system_clock_valid(time_t now);
bool system_clock_set_local(struct tm *value);
unsigned system_zone_count(void);
const char *system_zone_name(unsigned index);
