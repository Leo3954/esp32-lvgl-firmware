#pragma once

#include "lvgl.h"
#include <time.h>

enum { CLOCK_FACE_COUNT = 3 };

const char *clock_face_name(unsigned face);
lv_obj_t *clock_face_create(lv_obj_t *screen);
void clock_face_show(unsigned face, const struct tm *local, const char *zone);
