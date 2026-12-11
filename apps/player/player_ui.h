#pragma once

#include "board.h"

typedef enum { PLAYER_MUSIC, PLAYER_RECORDER, PLAYER_PHOTOS } player_page_t;

/* Call from the LVGL task or with the LVGL port lock held. */
void player_ui_start(void);
void player_ui_open(player_page_t page);
void player_ui_button(board_button_t button);
bool player_ui_close(void);
