#include "utility_ui.h"
#include "app_theme.h"
#include "esp_idf_version.h"
#include "media.h"
#include "power_monitor.h"
#include "system_settings.h"

enum { LEVELS = 5 };
enum { BATTERY_FILL_WIDTH = 164, BATTERY_FILL_HEIGHT = 54, CHARGE_FILL_MS = 1450, CHARGE_FADE_MS = 360 };

static lv_obj_t *screen;
static lv_obj_t *title;
static lv_obj_t *primary;
static lv_obj_t *body;
static lv_obj_t *bar;
static lv_obj_t *hint;
static lv_obj_t *charge_icon, *charge_level, *charge_flow;
static lv_timer_t *charge_timer;
static uint32_t charge_started;
static bool charge_running;
static utility_page_t current;
static bool brightness_error;
static bool stopwatch_running;
static uint32_t stopwatch_start;
static uint32_t stopwatch_saved;
enum { STOPWATCH_MAX_MS = 5999900 };

typedef enum { FOCUS, SHORT_BREAK, LONG_BREAK } focus_phase_t;
static struct {
    focus_phase_t phase;
    unsigned sessions;
    bool running, finished;
    uint32_t carried_ms, start_tick;
} focus;

static unsigned focus_duration(void)
{
    static const unsigned minutes[] = {25, 5, 15};
    return minutes[focus.phase] * 60;
}

static uint32_t focus_elapsed(void)
{
    return focus.carried_ms + (focus.running ? lv_tick_elaps(focus.start_tick) : 0);
}

static unsigned focus_remaining(void)
{
    unsigned total = focus_duration();
    unsigned elapsed = focus_elapsed() / 1000;
    return elapsed < total ? total - elapsed : 0;
}

static uint32_t stopwatch_elapsed(void)
{
    uint32_t current_ms = stopwatch_running ? lv_tick_elaps(stopwatch_start) : 0;
    uint32_t remaining = STOPWATCH_MAX_MS - stopwatch_saved;
    return current_ms >= remaining ? STOPWATCH_MAX_MS : stopwatch_saved + current_ms;
}

static void draw_charge_frame(uint32_t elapsed)
{
    unsigned phase = elapsed % (CHARGE_FILL_MS + CHARGE_FADE_MS);
    unsigned travel = phase < CHARGE_FILL_MS ? phase : CHARGE_FILL_MS;
    unsigned width = BATTERY_FILL_WIDTH * travel / CHARGE_FILL_MS;
    unsigned opacity = LV_OPA_80;
    if (phase > CHARGE_FILL_MS) {
        opacity = opacity * (CHARGE_FILL_MS + CHARGE_FADE_MS - phase) / CHARGE_FADE_MS;
    }
    lv_obj_set_width(charge_flow, width);
    lv_obj_set_style_bg_opa(charge_flow, (lv_opa_t)opacity, 0);
}

static void set_charging(bool charging)
{
    lv_obj_set_flag(charge_icon, LV_OBJ_FLAG_HIDDEN, !charging);
    if (charging == charge_running) return;

    charge_running = charging;
    if (charging) {
        charge_started = lv_tick_get();
        draw_charge_frame(0);
        lv_timer_reset(charge_timer);
        lv_timer_resume(charge_timer);
    } else {
        lv_timer_pause(charge_timer);
    }
}

static void tick_charge(lv_timer_t *timer)
{
    (void)timer;
    if (lv_screen_active() != screen) {
        set_charging(false);
        return;
    }
    draw_charge_frame(lv_tick_elaps(charge_started));
}

static lv_obj_t *battery_part(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *part = lv_obj_create(parent);
    lv_obj_remove_style_all(part);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(part, width, height);
    lv_obj_set_style_radius(part, radius, 0);
    lv_obj_set_style_bg_color(part, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(part, LV_OPA_COVER, 0);
    return part;
}

static void create_charge_icon(void)
{
    charge_icon = battery_part(screen, 194, 70, 0, 0x000000);
    lv_obj_set_style_bg_opa(charge_icon, LV_OPA_TRANSP, 0);
    lv_obj_align(charge_icon, LV_ALIGN_TOP_MID, 0, 79);
    lv_obj_t *terminal = battery_part(charge_icon, 13, 29, 4, 0x71dfae);
    lv_obj_align(terminal, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *shell = battery_part(charge_icon, 180, 70, 15, 0x152b2a);
    lv_obj_set_style_border_width(shell, 2, 0);
    lv_obj_set_style_border_color(shell, lv_color_hex(0x71dfae), 0);
    lv_obj_t *cell = battery_part(shell, BATTERY_FILL_WIDTH, BATTERY_FILL_HEIGHT, 9, 0x163d35);
    lv_obj_set_style_clip_corner(cell, true, 0);
    lv_obj_center(cell);
    charge_level = battery_part(cell, 0, BATTERY_FILL_HEIGHT, 0, 0x237455);
    charge_flow = battery_part(cell, 0, BATTERY_FILL_HEIGHT, 0, 0x26a87b);
    lv_obj_set_style_bg_grad_color(charge_flow, lv_color_hex(0x9cfbca), 0);
    lv_obj_set_style_bg_grad_dir(charge_flow, LV_GRAD_DIR_HOR, 0);

    lv_obj_t *badge = battery_part(shell, 40, 40, LV_RADIUS_CIRCLE, 0x183830);
    lv_obj_set_style_border_width(badge, 1, 0);
    lv_obj_set_style_border_color(badge, lv_color_hex(0x9cecce), 0);
    lv_obj_center(badge);
    lv_obj_t *bolt = app_theme_label(badge, LV_SYMBOL_CHARGE, false);
    lv_obj_set_style_text_font(bolt, app_theme_large_font(), 0);
    lv_obj_center(bolt);

    lv_obj_add_flag(charge_icon, LV_OBJ_FLAG_HIDDEN);
    charge_timer = lv_timer_create(tick_charge, 40, NULL);
    lv_timer_pause(charge_timer);
}

static void refresh(void)
{
    power_status_t power = {0};
    if (current == UTILITY_POWER) power = power_monitor_status();
    bool charging = current == UTILITY_POWER && power.source == POWER_CHARGING;
    set_charging(charging);
    lv_obj_align(primary, LV_ALIGN_TOP_MID, 0, charging ? 39 : 56);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, charging ? 162 : 131);
    lv_obj_add_flag(bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x42c2ec), LV_PART_INDICATOR);
    lv_obj_set_style_text_font(primary, app_theme_large_font(), 0);
    switch (current) {
    case UTILITY_DISPLAY:
        lv_label_set_text(title, LV_SYMBOL_EYE_OPEN "  Display");
        lv_label_set_text_fmt(primary, "%u%%", system_brightness());
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
        lv_bar_set_value(bar, system_brightness(), LV_ANIM_OFF);
        lv_label_set_text(body, brightness_error ? "Backlight adjustment failed" : "Screen brightness");
        lv_label_set_text(hint, "VOL+ / VOL-: Adjust   Hold BOOT: Home");
        break;
    case UTILITY_ABOUT:
        lv_label_set_text(title, LV_SYMBOL_LIST "  Device");
        lv_label_set_text(primary, "OLIGHKER");
        lv_label_set_text_fmt(body, "ESP32-S3-MOD-BV01-IPS280-LVGL\nESP32-S3-N16R8  |  IPS 320 x 240\nESP-IDF %s   LVGL %d.%d",
                              esp_get_idf_version(), LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR);
        lv_label_set_text(hint, "Hold BOOT: Home");
        break;
    case UTILITY_STOPWATCH: {
        unsigned tenths = stopwatch_elapsed() / 100;
        lv_label_set_text(title, LV_SYMBOL_PLAY "  Stopwatch");
        lv_label_set_text_fmt(primary, "%02u:%02u.%u", tenths / 600, tenths / 10 % 60, tenths % 10);
        lv_label_set_text(body, stopwatch_running ? "Running" : "VOL-: Reset while stopped");
        lv_label_set_text(hint, stopwatch_running ? "BOOT: Pause   Hold BOOT: Home" :
                                                    "BOOT: Start   Hold BOOT: Home");
        break;
    }
    case UTILITY_POWER: {
        lv_label_set_text(title, LV_SYMBOL_CHARGE "  Power");
        const char *source = power.source == POWER_CHARGING ? "USB Charging" :
                             power.source == POWER_USB ? "USB Power" :
                             power.source == POWER_BATTERY ? "Battery" : "Reading...";
        lv_label_set_text(primary, source);
        if (power.estimate_valid) {
            lv_label_set_text_fmt(body, "Estimated %u%%  |  %u mV%s", (unsigned)power.percent,
                                  (unsigned)power.millivolts, power.low ? "\nLow battery" : "");
            if (!charging) {
                lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
                lv_bar_set_value(bar, power.percent, LV_ANIM_OFF);
            }
        } else {
            lv_label_set_text(body, "Battery estimate unavailable");
        }
        if (charging) lv_obj_set_width(charge_level, power.estimate_valid ? BATTERY_FILL_WIDTH * power.percent / 100 : 0);
        lv_label_set_text(hint, "Hold BOOT: Home");
        break;
    }
    case UTILITY_POMODORO: {
        static const char *const phases[] = {"Focus session", "Short break", "Long break"};
        unsigned remaining = focus_remaining();
        lv_label_set_text(title, LV_SYMBOL_BELL "  Pomodoro");
        lv_obj_set_style_text_font(primary, &lv_font_montserrat_48, 0);
        lv_label_set_text_fmt(primary, "%02u:%02u", remaining / 60, remaining % 60);
        lv_obj_remove_flag(bar, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(bar, lv_color_hex(focus.phase == FOCUS ? 0xffa37f : 0x83efcb), LV_PART_INDICATOR);
        lv_bar_set_value(bar, remaining * 100 / focus_duration(), LV_ANIM_OFF);
        lv_label_set_text_fmt(body, "%s  |  %s\nCompleted focus sessions: %u", phases[focus.phase],
                              focus.finished ? "Next up" : focus.running ? "Running" :
                              focus.carried_ms ? "Paused" : "Ready", focus.sessions);
        lv_label_set_text(hint, focus.running ? "BOOT: Pause   Hold BOOT: Home" :
                              focus.carried_ms ? "BOOT: Resume   VOL-: Reset" : "BOOT: Start   Hold BOOT: Home");
        break;
    }
    }
}

void utility_ui_button(board_button_t button)
{
    if (current == UTILITY_DISPLAY && button != BOARD_BUTTON_SELECT) {
        unsigned brightness = system_setting_get(SETTING_BRIGHTNESS);
        unsigned next = brightness;
        if (button == BOARD_BUTTON_PREVIOUS && next + 1 < LEVELS) {
            ++next;
        } else if (button == BOARD_BUTTON_NEXT && next > 0) {
            --next;
        }
        if (next != brightness) {
            brightness_error = board_set_backlight_percent(system_brightness_for_level(next)) != ESP_OK;
            if (!brightness_error) {
                system_setting_set(SETTING_BRIGHTNESS, next);
            }
        }
    } else if (current == UTILITY_POMODORO) {
        if (button == BOARD_BUTTON_SELECT) {
            if (focus.running) {
                focus.carried_ms = focus_elapsed();
                focus.running = false;
            } else {
                focus.start_tick = lv_tick_get();
                focus.running = true;
                focus.finished = false;
            }
        } else if (!focus.running && button == BOARD_BUTTON_NEXT) {
            focus.carried_ms = 0;
            focus.finished = false;
        }
    } else if (current == UTILITY_STOPWATCH) {
        if (button == BOARD_BUTTON_SELECT) {
            if (stopwatch_running) {
                stopwatch_saved = stopwatch_elapsed();
                stopwatch_running = false;
            } else if (stopwatch_saved < STOPWATCH_MAX_MS) {
                stopwatch_start = lv_tick_get();
                stopwatch_running = true;
            }
        } else if (!stopwatch_running && button == BOARD_BUTTON_NEXT) {
            stopwatch_saved = 0;
        }
    }
    refresh();
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    static unsigned last_tenths;
    static uint32_t last_power_revision;
    static unsigned last_focus_remaining;
    unsigned focus_left = focus_remaining();
    bool focus_changed = focus_left != last_focus_remaining;
    if (focus.running && focus_left == 0) {
        if (focus.phase == FOCUS) {
            ++focus.sessions;
            focus.phase = focus.sessions % 4 == 0 ? LONG_BREAK : SHORT_BREAK;
        } else {
            focus.phase = FOCUS;
        }
        focus.running = false;
        focus.carried_ms = 0;
        focus.finished = true;
        focus_left = focus_duration();
        focus_changed = true;
        media_request_alarm();
    }
    last_focus_remaining = focus_left;
    uint32_t elapsed = stopwatch_elapsed();
    bool watch_changed = elapsed / 100 != last_tenths;
    if (stopwatch_running && elapsed == STOPWATCH_MAX_MS) {
        stopwatch_saved = elapsed;
        stopwatch_running = false;
        watch_changed = true;
    }
    last_tenths = elapsed / 100;
    uint32_t power_revision = power_monitor_status().revision;
    bool power_changed = power_revision != last_power_revision;
    last_power_revision = power_revision;
    if (lv_screen_active() == screen && ((current == UTILITY_STOPWATCH && watch_changed) ||
        (current == UTILITY_POWER && power_changed) ||
        (current == UTILITY_POMODORO && focus_changed))) {
        refresh();
    }
}

void utility_ui_start(void)
{
    screen = lv_obj_create(NULL);
    app_theme_screen(screen);
    title = app_theme_label(screen, "", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 15, 13);

    primary = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(primary, app_theme_large_font(), 0);
    lv_obj_align(primary, LV_ALIGN_TOP_MID, 0, 56);

    bar = lv_bar_create(screen);
    lv_obj_set_size(bar, 214, 8);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, 113);
    lv_obj_set_style_bg_color(bar, lv_color_hex(APP_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x42c2ec), LV_PART_INDICATOR);

    body = app_theme_label(screen, "", true);
    lv_obj_set_width(body, 286);
    lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(body, 4, 0);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, 131);
    create_charge_icon();
    hint = app_theme_toolbar(screen, "");
    lv_timer_create(tick, 100, NULL);
}

void utility_ui_open(utility_page_t page)
{
    current = page;
    app_theme_screen(screen);
    refresh();
    lv_screen_load(screen);
}
