#pragma once

#include "board.h"

void system_ui_start(void);
void system_ui_open_settings(void);
void system_ui_open_clock(void);
void system_ui_button(board_button_t button);
bool system_ui_close(void);
bool system_ui_clock_idle(void);
