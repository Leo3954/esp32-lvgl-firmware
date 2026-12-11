#include "oled_clock_face.h"
#include <string.h>

enum { DIAL_SIZE = 58, DIAL_CENTER = DIAL_SIZE / 2, TEXT_X = 64, TEXT_WIDTH = 62 };
static lv_obj_t *dial, *title_label, *time_label, *date_label, *hint_label;
static struct tm displayed;
static bool has_time;

static int radial_offset(int angle, int radius)
{
    int scaled = lv_trigo_sin(angle) * radius;
    int magnitude = scaled < 0 ? -scaled : scaled;
    int pixels = (magnitude + (1 << (LV_TRIGO_SHIFT - 1))) >> LV_TRIGO_SHIFT;
    return scaled < 0 ? -pixels : pixels;
}

static lv_point_precise_t point_at(int x, int y, int angle, int radius)
{
    return (lv_point_precise_t){x + radial_offset(angle, radius), y - radial_offset(angle + 90, radius)};
}

static void stroke(lv_layer_t *layer, int x, int y, int angle, int from, int to, int width)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_black();
    line.width = width;
    line.p1 = point_at(x, y, angle, from);
    line.p2 = point_at(x, y, angle, to);
    lv_draw_line(layer, &line);
}

static void draw_face(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(dial, &area);
    int x = area.x1 + DIAL_CENTER;
    int y = area.y1 + DIAL_CENTER;
    for (int i = 0; i < 12; ++i) stroke(layer, x, y, i * 30, i % 3 ? 23 : 20, 25, 1);
    if (!has_time) return;

    int hour = (displayed.tm_hour % 12) * 30 + displayed.tm_min / 2;
    int minute = displayed.tm_min * 6 + displayed.tm_sec / 10;
    int second = displayed.tm_sec * 6;
    stroke(layer, x, y, hour, 0, 13, 2);
    stroke(layer, x, y, minute, 0, 19, 1);
    stroke(layer, x, y, second, 5, 23, 1);
}

static lv_obj_t *clock_label(lv_obj_t *panel, const lv_font_t *font, int y, const char *text)
{
    lv_obj_t *label = lv_label_create(panel);
    lv_obj_remove_style_all(label);
    lv_obj_set_width(label, TEXT_WIDTH);
    lv_obj_set_pos(label, TEXT_X, y);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_black(), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *oled_clock_face_create(lv_obj_t *parent, const lv_font_t *font)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 128, 64);

    dial = lv_obj_create(panel);
    lv_obj_remove_style_all(dial);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dial, DIAL_SIZE, DIAL_SIZE);
    lv_obj_set_pos(dial, 2, 3);
    lv_obj_set_style_radius(dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dial, 1, 0);
    lv_obj_set_style_border_color(dial, lv_color_black(), 0);
    lv_obj_add_event_cb(dial, draw_face, LV_EVENT_DRAW_MAIN, NULL);

    title_label = clock_label(panel, font, 0, "Clock");
    time_label = clock_label(panel, font, 16, "--:--");
    date_label = clock_label(panel, font, 32, "Sync wait");
    hint_label = clock_label(panel, font, 48, "BOOT Set");
    return panel;
}

void oled_clock_face_update(const struct tm *local, const char *heading, bool idle)
{
    const char *hint = idle ? "Key Back" : "BOOT Set";
    if (strcmp(lv_label_get_text(title_label), heading)) lv_label_set_text(title_label, heading);
    if (strcmp(lv_label_get_text(hint_label), hint)) lv_label_set_text(hint_label, hint);
    if (!local) {
        if (!has_time) return;
        has_time = false;
        lv_label_set_text(time_label, "--:--");
        lv_label_set_text(date_label, "Sync wait");
    } else {
        bool time_changed = !has_time || local->tm_hour != displayed.tm_hour || local->tm_min != displayed.tm_min;
        bool date_changed = !has_time || local->tm_year != displayed.tm_year || local->tm_yday != displayed.tm_yday;
        if (!time_changed && !date_changed && local->tm_sec == displayed.tm_sec) return;
        char text[16];
        if (time_changed && strftime(text, sizeof(text), "%H:%M", local)) lv_label_set_text(time_label, text);
        if (date_changed && strftime(text, sizeof(text), "%m-%d", local)) lv_label_set_text(date_label, text);
        displayed = *local;
        has_time = true;
    }
    lv_obj_invalidate(dial);
}
