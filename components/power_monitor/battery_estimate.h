#pragma once

#include "power_monitor.h"

typedef struct {
    int voltage_q8;
    unsigned voltage_streak;
    unsigned invalid_streak;
    unsigned charging_streak;
    unsigned completion_window;
    unsigned full_streak;
    unsigned empty_streak;
    unsigned step_seconds;
    uint8_t percent;
    bool present;
    bool ready;
    bool full;
} battery_estimate_t;

/* Advance once per second using a calibrated, median-filtered VBAT sample. */
void battery_estimate_sample(battery_estimate_t *model, power_source_t source, bool valid, uint16_t millivolts);
