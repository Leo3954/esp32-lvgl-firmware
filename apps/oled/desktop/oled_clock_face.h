#pragma once

#include "lvgl.h"
#include <time.h>

lv_obj_t *oled_clock_face_create(lv_obj_t *parent, const lv_font_t *font);
void oled_clock_face_update(const struct tm *local, const char *heading, bool idle);
