#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t board_battery_init(void);
esp_err_t board_battery_read_mv(uint16_t *millivolts);
