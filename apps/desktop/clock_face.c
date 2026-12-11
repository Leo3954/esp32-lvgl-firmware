#include "clock_face.h"
#include "app_theme.h"

enum { DIGITAL, SPLIT, ANALOG };
enum { DIAL_RADIUS = 68 };

static const struct {
    const char *name;
    uint32_t color;
    uint32_t background;
} styles[CLOCK_FACE_COUNT] = {
    [DIGITAL] = {"Digital", 0x76e8ff, 0x132535},
    [SPLIT] = {"Flip", 0xffd7a3, 0x292137},
    [ANALOG] = {"Analog", 0x92efd2, 0x152a2b},
};

static lv_obj_t *panel, *digital, *split[2], *separator, *dial, *hands[3], *date, *zone_label, *seconds, *progress;
static lv_point_precise_t hand_points[3][2];

const char *clock_face_name(unsigned face)
{
    return styles[face % CLOCK_FACE_COUNT].name;
}

static lv_obj_t *box(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    return object;
}

static int offset(int angle, int distance)
{
    return (lv_trigo_sin(angle) * distance) / (1 << LV_TRIGO_SHIFT);
}

static void position_hand(unsigned index, int angle, int length)
{
    lv_obj_invalidate(hands[index]);
    hand_points[index][0] = (lv_point_precise_t){DIAL_RADIUS, DIAL_RADIUS};
    hand_points[index][1] = (lv_point_precise_t){
        DIAL_RADIUS + offset(angle, length), DIAL_RADIUS - offset(angle + 90, length)
    };
    lv_line_set_points_mutable(hands[index], hand_points[index], 2);
    lv_obj_invalidate(hands[index]);
}

static lv_obj_t *digits(lv_obj_t *parent, int width)
{
    lv_obj_t *label = app_theme_label(parent, "", false);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_48, 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(label, width);
    return label;
}

lv_obj_t *clock_face_create(lv_obj_t *screen)
{
    panel = box(screen, 294, 158, 16, styles[DIGITAL].background);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 39);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(APP_BORDER), 0);

    digital = digits(panel, 202);
    lv_obj_align(digital, LV_ALIGN_TOP_LEFT, 22, 15);
    for (unsigned i = 0; i < 2; ++i) {
        split[i] = box(panel, 90, 63, 10, 0x40324c);
        lv_obj_align(split[i], LV_ALIGN_TOP_LEFT, 25 + i * 101, 13);
        lv_obj_center(digits(split[i], 88));
    }
    separator = app_theme_label(panel, ":", false);
    lv_obj_align(separator, LV_ALIGN_TOP_LEFT, 116, 35);

    dial = box(panel, DIAL_RADIUS * 2, DIAL_RADIUS * 2, LV_RADIUS_CIRCLE, 0x0d1f22);
    lv_obj_align(dial, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_set_style_outline_width(dial, 1, 0);
    lv_obj_set_style_outline_color(dial, lv_color_hex(0x487671), 0);
    for (int i = 0; i < 12; ++i) {
        int size = i % 3 == 0 ? 6 : 3;
        lv_obj_t *tick = box(dial, size, size, LV_RADIUS_CIRCLE, i % 3 == 0 ? 0xeafcff : 0x61908b);
        lv_obj_align(tick, LV_ALIGN_CENTER, offset(i * 30, 55), -offset(i * 30 + 90, 55));
    }
    for (unsigned i = 0; i < 3; ++i) {
        hands[i] = lv_line_create(dial);
        lv_obj_set_pos(hands[i], 0, 0);
        lv_obj_set_size(hands[i], DIAL_RADIUS * 2, DIAL_RADIUS * 2);
        lv_obj_set_style_line_rounded(hands[i], true, 0);
        lv_obj_set_style_line_width(hands[i], 5 - i * 2, 0);
        lv_obj_set_style_line_color(hands[i], lv_color_hex(i == 2 ? 0xff9d7e : 0xf4ffff), 0);
    }
    lv_obj_center(box(dial, 8, 8, LV_RADIUS_CIRCLE, 0xff9d7e));

    seconds = app_theme_label(panel, "", false);
    lv_obj_set_size(seconds, 49, 28);
    lv_obj_set_style_text_align(seconds, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(seconds, 4, 0);
    lv_obj_set_style_bg_color(seconds, lv_color_hex(0x283b4d), 0);
    lv_obj_set_style_bg_opa(seconds, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(seconds, 8, 0);
    date = app_theme_label(panel, "", false);
    zone_label = app_theme_label(panel, "", true);
    lv_obj_set_style_text_font(zone_label, LV_FONT_DEFAULT, 0);
    lv_label_set_long_mode(zone_label, LV_LABEL_LONG_MODE_WRAP);
    progress = lv_bar_create(panel);
    lv_obj_set_size(progress, 235, 3);
    lv_obj_align(progress, LV_ALIGN_TOP_MID, 0, 88);
    lv_bar_set_range(progress, 0, 60);
    lv_obj_set_style_bg_color(progress, lv_color_hex(APP_BORDER), LV_PART_MAIN);
    return panel;
}

void clock_face_show(unsigned face, const struct tm *local, const char *zone)
{
    face %= CLOCK_FACE_COUNT;
    bool analog = face == ANALOG;
    lv_color_t accent = lv_color_hex(styles[face].color);
    lv_obj_set_style_bg_color(panel, lv_color_hex(styles[face].background), 0);
    lv_obj_set_flag(digital, LV_OBJ_FLAG_HIDDEN, face != DIGITAL);
    lv_obj_set_flag(split[0], LV_OBJ_FLAG_HIDDEN, face != SPLIT);
    lv_obj_set_flag(split[1], LV_OBJ_FLAG_HIDDEN, face != SPLIT);
    lv_obj_set_flag(separator, LV_OBJ_FLAG_HIDDEN, face != SPLIT);
    lv_obj_set_flag(dial, LV_OBJ_FLAG_HIDDEN, !analog);
    lv_obj_set_flag(seconds, LV_OBJ_FLAG_HIDDEN, analog);
    lv_obj_set_flag(progress, LV_OBJ_FLAG_HIDDEN, analog);
    lv_obj_set_style_text_color(seconds, accent, 0);
    lv_obj_set_style_bg_color(progress, accent, LV_PART_INDICATOR);
    lv_bar_set_value(progress, local->tm_sec + 1, LV_ANIM_OFF);
    if (face == DIGITAL) {
        lv_label_set_text_fmt(digital, "%02d:%02d", local->tm_hour, local->tm_min);
    } else if (face == SPLIT) {
        lv_label_set_text_fmt(lv_obj_get_child(split[0], 0), "%02d", local->tm_hour);
        lv_label_set_text_fmt(lv_obj_get_child(split[1], 0), "%02d", local->tm_min);
    } else {
        position_hand(0, (local->tm_hour % 12) * 30 + local->tm_min / 2, 32);
        position_hand(1, local->tm_min * 6 + local->tm_sec / 10, 46);
        position_hand(2, local->tm_sec * 6, 51);
    }
    if (!analog) lv_label_set_text_fmt(seconds, "%02d", local->tm_sec);
    lv_obj_align(seconds, LV_ALIGN_TOP_RIGHT, -19, 33);

    char calendar[40];
    strftime(calendar, sizeof(calendar), analog ? "%a\n%b %d, %Y" : "%a  |  %Y-%m-%d", local);
    lv_label_set_text(date, calendar);
    lv_label_set_text(zone_label, zone);
    lv_obj_set_width(zone_label, analog ? 124 : 254);
    lv_obj_set_style_text_align(zone_label, analog ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(date, analog ? LV_ALIGN_TOP_LEFT : LV_ALIGN_TOP_MID, analog ? 157 : 0, analog ? 37 : 101);
    lv_obj_align(zone_label, analog ? LV_ALIGN_TOP_LEFT : LV_ALIGN_TOP_MID, analog ? 157 : 0, analog ? 94 : 125);
}
