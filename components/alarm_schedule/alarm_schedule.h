#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

enum { ALARM_SLOTS = 5 };

typedef struct {
    uint8_t hour, minute, days, enabled, used;
} alarm_config_t;

void alarm_schedule_start(void);
const alarm_config_t *alarm_schedule_get(unsigned slot);
bool alarm_schedule_save(unsigned slot, alarm_config_t config);
void alarm_schedule_update(time_t now, uint32_t tick);
bool alarm_schedule_armed(void);
uint8_t alarm_schedule_ringing(void);
void alarm_schedule_dismiss(bool snooze, uint32_t tick);
