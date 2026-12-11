#pragma once

#include "board.h"
#include "oled_app_text.h"
#include <stdint.h>

typedef enum {
    OLED_SKY_NONE, OLED_SKY_CLEAR, OLED_SKY_PARTLY_CLOUDY, OLED_SKY_CLOUDY,
    OLED_SKY_FOG, OLED_SKY_RAIN, OLED_SKY_SNOW, OLED_SKY_THUNDER,
} oled_sky_t;

void oled_weather_open(void);
void oled_weather_button(board_button_t button);
bool oled_weather_back(void);
void oled_weather_tick(uint32_t now, bool online, bool clock_valid);
oled_sky_t oled_weather_text(oled_app_text_t *text, bool online, bool clock_valid);
