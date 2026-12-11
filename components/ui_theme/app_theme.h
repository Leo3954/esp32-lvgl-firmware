#pragma once

#include "lvgl.h"

enum {
    APP_BG = 0x101522,
    APP_SURFACE = 0x1b2536,
    APP_BORDER = 0x30455f,
    APP_TEXT = 0xffffff,
    APP_MUTED = 0xd8e4f1,
    APP_FOCUS = 0x255980,
};

void app_theme_screen(lv_obj_t *screen);
lv_obj_t *app_theme_toolbar(lv_obj_t *screen, const char *text);
lv_obj_t *app_theme_label(lv_obj_t *parent, const char *text, bool subdued);
lv_obj_t *app_theme_tile(lv_obj_t *parent, const char *symbol, uint32_t top, uint32_t bottom);
const lv_font_t *app_theme_large_font(void);
const lv_font_t *app_theme_text_font(void);
void app_theme_localize(lv_obj_t *label, const char *english, const char *chinese);
uint32_t app_theme_background(void);
