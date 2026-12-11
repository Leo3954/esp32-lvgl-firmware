#pragma once

#include "board.h"
#include <stdint.h>

void alarm_ui_open(void);
void alarm_ui_button(board_button_t button);
bool alarm_ui_close(void);
void alarm_ui_update_ring(uint8_t alarms);
