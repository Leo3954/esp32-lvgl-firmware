#include "calendar_ui.h"
#include "app_theme.h"
#include "system_settings.h"
#include <time.h>

enum { FIRST_YEAR = 2020, LAST_YEAR = 2099, DAYS_SHOWN = 42 };
static lv_obj_t *screen, *title, *heading, *hint, *days[DAYS_SHOWN];
static struct tm today;
static bool has_time, follow_today;
static int year, month;

static bool read_today(struct tm *date)
{
    time_t now = time(NULL);
    return system_clock_valid(now) && localtime_r(&now, date) != NULL;
}

static void refresh(void)
{
    static const int month_lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    static const char *const months[] = {"January", "February", "March", "April", "May", "June",
                                         "July", "August", "September", "October", "November", "December"};
    app_theme_localize(title, "Calendar", "日历");
    if (follow_today && !has_time) {
        lv_label_set_text(heading, "Set time in Clock");
        lv_label_set_text(hint, "Hold BOOT: Home");
        for (unsigned i = 0; i < DAYS_SHOWN; ++i) {
            lv_label_set_text(days[i], "");
            lv_obj_set_style_bg_color(days[i], lv_color_hex(0x172234), 0);
        }
        return;
    }
    lv_label_set_text_fmt(heading, "%s %d", months[month], year);
    lv_label_set_text(hint, "VOL+/-: Month   BOOT: Today");
    struct tm start = {.tm_year = year - 1900, .tm_mon = month, .tm_mday = 1, .tm_hour = 12, .tm_isdst = -1};
    mktime(&start);
    int offset = (start.tm_wday + 6) % 7;
    int last = month_lengths[month] + (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
    for (int i = 0; i < DAYS_SHOWN; ++i) {
        int day = i - offset + 1;
        bool highlight = has_time && today.tm_year + 1900 == year && today.tm_mon == month && today.tm_mday == day;
        bool in_month = day >= 1 && day <= last;
        bool weekend = i % 7 >= 5;
        uint32_t fill = highlight ? 0x2d6db1 : !in_month ? 0x172234 : weekend ? 0x3c2c42 : 0x22354c;
        lv_obj_set_style_bg_color(days[i], lv_color_hex(fill), 0);
        lv_obj_set_style_text_color(days[i], lv_color_hex(weekend && !highlight ? 0xffc09e : APP_TEXT), 0);
        if (in_month) lv_label_set_text_fmt(days[i], "%d", day);
        else lv_label_set_text(days[i], "");
    }
}

static void select_today(void)
{
    follow_today = true;
    has_time = read_today(&today);
    if (has_time) {
        year = today.tm_year + 1900;
        month = today.tm_mon;
    }
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (lv_screen_active() != screen) return;
    struct tm current;
    bool valid = read_today(&current);
    if (valid != has_time || (valid && (today.tm_year != current.tm_year || today.tm_yday != current.tm_yday))) {
        if (follow_today) select_today();
        else {
            has_time = valid;
            if (valid) today = current;
        }
        refresh();
    }
}

void calendar_ui_button(board_button_t button)
{
    if (button == BOARD_BUTTON_SELECT) {
        select_today();
    } else if (has_time) {
        int next = year * 12 + month + (button == BOARD_BUTTON_PREVIOUS ? -1 : 1);
        if (next >= FIRST_YEAR * 12 && next < (LAST_YEAR + 1) * 12) {
            year = next / 12;
            month = next % 12;
            follow_today = false;
        }
    }
    refresh();
}

static void create_screen(void)
{
    screen = lv_obj_create(NULL);
    title = app_theme_label(screen, "Calendar", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 11);
    heading = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_18, 0);
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 33);
    static const char *const weekdays[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
    for (unsigned i = 0; i < 7; ++i) {
        lv_obj_t *label = app_theme_label(screen, weekdays[i], true);
        lv_obj_set_width(label, 36);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        if (i >= 5) lv_obj_set_style_text_color(label, lv_color_hex(0xffc09e), 0);
        lv_obj_align(label, LV_ALIGN_TOP_LEFT, 16 + 42 * i, 60);
    }
    for (unsigned i = 0; i < DAYS_SHOWN; ++i) {
        days[i] = app_theme_label(screen, "", false);
        lv_obj_set_size(days[i], 36, 19);
        lv_obj_set_style_radius(days[i], 5, 0);
        lv_obj_set_style_text_align(days[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_bg_opa(days[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(days[i], lv_color_hex(APP_FOCUS), 0);
        lv_obj_align(days[i], LV_ALIGN_TOP_LEFT, 16 + 42 * (i % 7), 80 + 20 * (i / 7));
    }
    hint = app_theme_toolbar(screen, "");
    lv_timer_create(tick, 1000, NULL);
}

void calendar_ui_open(void)
{
    if (!screen) create_screen();
    select_today();
    app_theme_screen(screen);
    refresh();
    lv_screen_load(screen);
}
