#pragma once

#include "esp_err.h"
#include <stdbool.h>

esp_err_t alarm_play(bool (*ringing)(void));
