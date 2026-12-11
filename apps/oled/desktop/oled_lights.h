#pragma once

#include "board.h"
#include "oled_app_text.h"
#include <stdint.h>

void oled_lights_start(void);
void oled_lights_off(void);
void oled_lights_button(board_button_t button, uint32_t now);
void oled_lights_tick(uint32_t now);
void oled_lights_text(oled_app_text_t *text);
