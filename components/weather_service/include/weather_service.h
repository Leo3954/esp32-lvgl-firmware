#pragma once

#include <stdbool.h>

enum { WEATHER_DAYS = 3 };
typedef struct {
    char date[11];
    int code, low, high, rain;
} weather_day_t;

typedef struct {
    bool busy, failed, has_data;
    unsigned revision;
    int temperature, code;
    weather_day_t days[WEATHER_DAYS];
} weather_forecast_t;

unsigned weather_city_count(void);
const char *weather_city_name(unsigned city);
const char *weather_description(int code);
void weather_request(unsigned city, bool manual);
weather_forecast_t weather_forecast(unsigned city);
