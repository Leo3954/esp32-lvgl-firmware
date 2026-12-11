#pragma once

#include "board.h"

typedef enum {
    UTILITY_DISPLAY, UTILITY_ABOUT, UTILITY_STOPWATCH, UTILITY_POWER,
    UTILITY_POMODORO,
} utility_page_t;

void utility_ui_start(void);
void utility_ui_open(utility_page_t page);
void utility_ui_button(board_button_t button);
