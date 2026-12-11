#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { POWER_UNKNOWN, POWER_BATTERY, POWER_USB, POWER_CHARGING } power_source_t;

typedef struct {
    uint32_t revision;
    power_source_t source;
    uint16_t millivolts;
    uint8_t percent;
    bool estimate_valid;
    bool low;
} power_status_t;

void power_monitor_start(void);
power_status_t power_monitor_status(void);
