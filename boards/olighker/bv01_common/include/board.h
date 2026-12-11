#pragma once

#include <stdbool.h>
#include "esp_err.h"

typedef enum {
    BOARD_BUTTON_PREVIOUS,
    BOARD_BUTTON_NEXT,
    BOARD_BUTTON_SELECT,
    BOARD_BUTTON_COUNT,
} board_button_t;

esp_err_t board_start(void);
esp_err_t board_enable_backlight(void);
esp_err_t board_set_backlight_percent(unsigned percent);
bool board_button_pressed(board_button_t button);
bool board_power_input_good(void);
bool board_power_charging(void);
esp_err_t board_sleep_until_usb(void);
esp_err_t board_user_led_init(void);
esp_err_t board_user_led_set(bool on);
