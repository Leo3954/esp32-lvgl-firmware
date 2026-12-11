#include "desktop_ui.h"
#include "alarm_schedule.h"
#include "alarm_ui.h"
#include "app_theme.h"
#include "board.h"
#include "calendar_ui.h"
#include "esp_log.h"
#include "led_ui.h"
#include "lights_ui.h"
#include "lvgl.h"
#include "media.h"
#include "network_service.h"
#include "player_ui.h"
#include "power_monitor.h"
#include "storage_ui.h"
#include "system_settings.h"
#include "system_ui.h"
#include "utility_ui.h"
#include "weather_ui.h"
#include <stdio.h>
#include <string.h>

extern const lv_font_t desktop_hans_font;
extern const lv_image_dsc_t device_icon;

typedef enum { VIEW_HOME, VIEW_MEDIA, VIEW_STORAGE, VIEW_LIGHTS, VIEW_LED, VIEW_UTILITY, VIEW_SETTINGS,
               VIEW_CLOCK, VIEW_CALENDAR, VIEW_WEATHER, VIEW_ALARM } desktop_view_t;

typedef struct {
    const char *name, *chinese;
    const char *symbol;
    uint32_t top, bottom;
    desktop_view_t view;
    unsigned page;
} desktop_app_t;

static const desktop_app_t apps[] = {
    { "Music", "音乐", LV_SYMBOL_AUDIO, 0xffa6bc, 0xe34d7b, VIEW_MEDIA, PLAYER_MUSIC },
    { "Settings", "设置", LV_SYMBOL_SETTINGS, 0xb5cbdc, 0x6687a7, VIEW_SETTINGS, 0 },
    { "Photos", "相册", LV_SYMBOL_IMAGE, 0x88f2e4, 0x25a9bb, VIEW_MEDIA, PLAYER_PHOTOS },
    { "Lights", "灯光", LV_SYMBOL_TINT, 0xaceda4, 0x4cb975, VIEW_LIGHTS, 0 },
    { "Display", "屏幕", LV_SYMBOL_EYE_OPEN, 0xffd2a1, 0xe98941, VIEW_UTILITY, UTILITY_DISPLAY },
    { "TF Card", "存储", LV_SYMBOL_SD_CARD, 0x92d7ff, 0x428dde, VIEW_STORAGE, 0 },
    { "Alarm", "闹钟", LV_SYMBOL_BELL, 0xffc6a5, 0xf1845e, VIEW_ALARM, 0 },
    { "Device", "设备", NULL, 0x83dfd4, 0x259c9d, VIEW_UTILITY, UTILITY_ABOUT },
    { "Stopwatch", "秒表", LV_SYMBOL_PLAY, 0xc8bdff, 0x826de1, VIEW_UTILITY, UTILITY_STOPWATCH },
    { "Power", "电源", LV_SYMBOL_CHARGE, 0x9aefcb, 0x37ae95, VIEW_UTILITY, UTILITY_POWER },
    { "Clock", "时钟", NULL, 0xa8e0ff, 0x4c9dca, VIEW_CLOCK, 0 },
    { "Record", "录音", LV_SYMBOL_EDIT, 0xd0b8ff, 0x9465e4, VIEW_MEDIA, PLAYER_RECORDER },
    { "Focus", "专注", LV_SYMBOL_BELL, 0xffbcaa, 0xdc6c78, VIEW_UTILITY, UTILITY_POMODORO },
    { "LED", NULL, LV_SYMBOL_POWER, 0x98c9ff, 0x5984eb, VIEW_LED, 0 },
    { "Calendar", "日历", LV_SYMBOL_LIST, 0xfbc1d6, 0xd478a5, VIEW_CALENDAR, 0 },
    { "Weather", "天气", LV_SYMBOL_EYE_OPEN, 0xa7e8ff, 0x378edb, VIEW_WEATHER, 0 },
};
enum {
    APP_COUNT = sizeof(apps) / sizeof(apps[0]), APPS_PER_PAGE = 8,
    DESKTOP_PAGES = (APP_COUNT + APPS_PER_PAGE - 1) / APPS_PER_PAGE,
    HOLD_MS = 700, CARD_WIDTH = 74, CARD_HEIGHT = 76, CARD_ROW_PITCH = 81, CARD_FIRST_Y = 43,
    CARD_ICON_Y = 1, CARD_LABEL_Y = 55,
};

static lv_obj_t *home;
static lv_obj_t *home_clock;
static lv_obj_t *cards[APP_COUNT];
static lv_obj_t *card_names[APP_COUNT];
static lv_obj_t *alarm_status;
static lv_obj_t *power_label;
static lv_obj_t *wifi_label;
static lv_obj_t *tf_label;
static lv_obj_t *home_hint;
static lv_obj_t *splash, *splash_progress;
static unsigned selected;
static desktop_view_t view;
static bool returning_home;
static bool player_from_storage;
static bool pressed[BOARD_BUTTON_COUNT];
static unsigned stable_samples[BOARD_BUTTON_COUNT];
static bool boot_press_seen;
static uint32_t boot_pressed_at;
static uint32_t last_power_revision = UINT32_MAX;
static uint32_t low_notice_tick;
static bool low_notice;
static bool last_low;
static bool screen_off;
static lv_obj_t *shutdown_panel;
static uint32_t shutdown_tick;
static bool shutting_down;
static uint32_t activity_tick, splash_tick;
static uint32_t home_clock_tick;
static uint32_t alarm_poll_tick;
static bool alarm_presented;
static net_state_t last_network_state = NET_ERROR;
static int last_media_state = -1;

static void update_home_clock(void)
{
    time_t now = time(NULL);
    struct tm local;
    char hhmm[6];
    bool valid = system_clock_valid(now) && localtime_r(&now, &local) &&
                 strftime(hhmm, sizeof(hhmm), "%H:%M", &local) != 0;
    bool show_chinese_hint = !valid && system_setting_get(SETTING_LANGUAGE);
    const char *text = valid ? hhmm : (show_chinese_hint ? "等待更新" : "Awaiting sync");
    if (strcmp(lv_label_get_text(home_clock), text) != 0) {
        const lv_font_t *font = valid ? &lv_font_montserrat_18 :
                                (show_chinese_hint ? &desktop_hans_font : app_theme_text_font());
        lv_obj_set_style_text_font(home_clock, font, 0);
        lv_obj_set_style_text_color(home_clock, lv_color_hex(valid ? APP_TEXT : APP_MUTED), 0);
        lv_label_set_text(home_clock, text);
    }
    home_clock_tick = lv_tick_get();
}

static void show_home_hint(void)
{
    if (low_notice) {
        app_theme_localize(home_hint, LV_SYMBOL_WARNING "  Low battery. Connect USB.", "电量低，请连接电源");
        lv_obj_set_style_text_color(home_hint, lv_color_hex(0xff956d), 0);
    } else {
        char en[60], zh[80];
        unsigned page = selected / APPS_PER_PAGE + 1;
        snprintf(en, sizeof(en), "%u/%u   VOL+/-: Select   BOOT: Open", page, DESKTOP_PAGES);
        snprintf(zh, sizeof(zh), "%u/%u   音量键选择    短按打开", page, DESKTOP_PAGES);
        lv_obj_set_style_text_font(home_hint, LV_FONT_DEFAULT, 0);
        app_theme_localize(home_hint, en, zh);
        lv_obj_set_style_text_color(home_hint, lv_color_hex(APP_MUTED), 0);
    }
}

static const char *battery_icon(unsigned level)
{
    if (level >= 90) return LV_SYMBOL_BATTERY_FULL;
    if (level >= 65) return LV_SYMBOL_BATTERY_3;
    if (level >= 35) return LV_SYMBOL_BATTERY_2;
    if (level > 10) return LV_SYMBOL_BATTERY_1;
    return LV_SYMBOL_BATTERY_EMPTY;
}

static void show_focus(void)
{
    unsigned page = selected / APPS_PER_PAGE;
    for (unsigned i = 0; i < APP_COUNT; ++i) {
        lv_obj_set_flag(cards[i], LV_OBJ_FLAG_HIDDEN, i / APPS_PER_PAGE != page);
        bool focus = i == selected;
        app_theme_localize(card_names[i], apps[i].name, apps[i].chinese);
        bool stopwatch = apps[i].view == VIEW_UTILITY && apps[i].page == UTILITY_STOPWATCH;
        bool english = !system_setting_get(SETTING_LANGUAGE);
        if (english && (stopwatch || apps[i].view == VIEW_CALENDAR)) {
            lv_obj_set_style_text_font(card_names[i], LV_FONT_DEFAULT, 0);
        }
        lv_obj_set_style_text_letter_space(card_names[i], english && stopwatch ? -1 : 0, 0);
        lv_obj_set_style_bg_opa(cards[i], focus ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_outline_opa(cards[i], focus ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    show_home_hint();
}

static void update_home_status(void)
{
    media_state_t media = media_state();
    if ((int)media != last_media_state) {
        uint32_t color = APP_TEXT;
        if (media == MEDIA_SCANNING || media == MEDIA_OFFLINE) color = 0x8092ab;
        if (media == MEDIA_CARD_ERROR || media == MEDIA_LIST_ERROR) color = 0xffbd75;
        lv_obj_set_style_text_color(tf_label, lv_color_hex(color), 0);
        last_media_state = media;
    }
    lv_obj_set_flag(alarm_status, LV_OBJ_FLAG_HIDDEN, !alarm_schedule_armed());
    net_state_t net = network_status().state;
    if (net != last_network_state) {
        bool visible = net == NET_ONLINE || net == NET_CONNECTING || net == NET_SETUP ||
                       net == NET_SETUP_FAILED || net == NET_SETUP_TEST;
        lv_obj_set_flag(wifi_label, LV_OBJ_FLAG_HIDDEN, !visible);
        last_network_state = net;
    }
    power_status_t power = power_monitor_status();
    if (power.revision != last_power_revision) {
        uint32_t color = APP_TEXT;
        switch (power.source) {
        case POWER_USB:
            lv_label_set_text(power_label, LV_SYMBOL_USB " USB");
            break;
        case POWER_CHARGING:
            lv_label_set_text_fmt(power_label, "USB %s%s", battery_icon(power.estimate_valid ? power.percent : 0),
                                  LV_SYMBOL_CHARGE);
            color = 0x78e4b2;
            break;
        case POWER_BATTERY:
            if (power.estimate_valid) {
                lv_label_set_text_fmt(power_label, "%s %u%%", battery_icon(power.percent), (unsigned)power.percent);
            } else {
                lv_label_set_text(power_label, LV_SYMBOL_BATTERY_EMPTY " --%");
            }
            color = power.low ? 0xff7474 : APP_TEXT;
            break;
        case POWER_UNKNOWN:
            lv_label_set_text(power_label, "--");
            break;
        }
        lv_obj_set_style_text_color(power_label, lv_color_hex(color), 0);
        last_power_revision = power.revision;
    }
    if (power.low && !last_low) {
        low_notice = true;
        low_notice_tick = lv_tick_get();
        show_home_hint();
    } else if (low_notice && (!power.low || lv_tick_elaps(low_notice_tick) >= 4500)) {
        low_notice = false;
        show_home_hint();
    }
    last_low = power.low;
}

static void show_home(void)
{
    returning_home = false;
    view = VIEW_HOME;
    app_theme_screen(home);
    show_focus();
    update_home_clock();
    update_home_status();
    lv_screen_load(home);
}

static void finish_player(void)
{
    returning_home = false;
    if (player_from_storage) {
        player_from_storage = false;
        view = VIEW_STORAGE;
        storage_ui_open();
    } else {
        show_home();
    }
}

static void handle_button(board_button_t button, bool held)
{
    if (alarm_schedule_ringing()) {
        alarm_schedule_dismiss(button == BOARD_BUTTON_PREVIOUS, lv_tick_get());
        media_set_wake_alarm(false);
        alarm_ui_update_ring(0);
        alarm_presented = false;
        activity_tick = lv_tick_get();
        return;
    }
    if (returning_home || splash) {
        return;
    }
    if (view == VIEW_HOME) {
        if (button == BOARD_BUTTON_PREVIOUS) {
            selected = selected ? selected - 1 : APP_COUNT - 1;
            show_focus();
        } else if (button == BOARD_BUTTON_NEXT) {
            selected = (selected + 1) % APP_COUNT;
            show_focus();
        } else if (!held) {
            const desktop_app_t *app = &apps[selected];
            view = app->view;
            switch (view) {
            case VIEW_MEDIA: player_ui_open(app->page); break;
            case VIEW_STORAGE: storage_ui_open(); break;
            case VIEW_LIGHTS: lights_ui_open(); break;
            case VIEW_LED: led_ui_open(); break;
            case VIEW_UTILITY: utility_ui_open(app->page); break;
            case VIEW_SETTINGS: system_ui_open_settings(); break;
            case VIEW_CLOCK: system_ui_open_clock(); break;
            case VIEW_CALENDAR: calendar_ui_open(); break;
            case VIEW_WEATHER: weather_ui_open(); break;
            case VIEW_ALARM: alarm_ui_open(); break;
            case VIEW_HOME: break;
            }
        }
    } else if (held) {
        if (view == VIEW_MEDIA) {
            if (player_ui_close()) finish_player();
            else returning_home = true;
        } else if (view == VIEW_ALARM && !alarm_ui_close()) {
            return;
        } else if ((view != VIEW_SETTINGS && view != VIEW_CLOCK) || system_ui_close()) {
            show_home();
        }
    } else if (view == VIEW_MEDIA) {
        player_ui_button(button);
    } else if (view == VIEW_STORAGE) {
        player_page_t destination;
        if (storage_ui_button(button, &destination)) {
            player_from_storage = true;
            view = VIEW_MEDIA;
            player_ui_open(destination);
        }
    } else if (view == VIEW_LIGHTS) {
        lights_ui_button(button);
    } else if (view == VIEW_LED) {
        led_ui_button(button);
    } else if (view == VIEW_SETTINGS || view == VIEW_CLOCK) {
        system_ui_button(button);
    } else if (view == VIEW_CALENDAR) {
        calendar_ui_button(button);
    } else if (view == VIEW_WEATHER) {
        weather_ui_button(button);
    } else if (view == VIEW_ALARM) {
        alarm_ui_button(button);
    } else {
        utility_ui_button(button);
    }
}

static bool wake_on_key(void)
{
    bool down = false;
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        pressed[i] = board_button_pressed(i);
        down |= pressed[i];
        stable_samples[i] = 0;
    }
    if (down) {
        if (board_set_backlight_percent(system_brightness()) != ESP_OK) board_enable_backlight();
        screen_off = false;
        activity_tick = lv_tick_get();
        boot_press_seen = false;
    }
    return down;
}

static bool check_empty_battery(void)
{
    power_status_t power = power_monitor_status();
    bool usb = board_power_input_good();
    bool empty = power.source == POWER_BATTERY && power.estimate_valid && power.percent == 0;
    if (usb || (!shutting_down && !empty)) {
        if (shutting_down) {
            shutting_down = false;
            media_set_shutdown(false);
            lv_obj_add_flag(shutdown_panel, LV_OBJ_FLAG_HIDDEN);
        }
        return false;
    }
    if (!shutting_down) {
        shutting_down = true;
        shutdown_tick = lv_tick_get();
        media_set_shutdown(true);
        if (board_set_backlight_percent(system_brightness()) != ESP_OK) board_enable_backlight();
        screen_off = false;
        if (!shutdown_panel) {
            shutdown_panel = lv_obj_create(lv_layer_top());
            lv_obj_remove_style_all(shutdown_panel);
            lv_obj_remove_flag(shutdown_panel, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(shutdown_panel, lv_pct(100), lv_pct(100));
            lv_obj_set_style_bg_color(shutdown_panel, lv_color_hex(APP_BG), 0);
            lv_obj_set_style_bg_opa(shutdown_panel, LV_OPA_COVER, 0);
            lv_obj_t *heading = app_theme_label(shutdown_panel, LV_SYMBOL_BATTERY_EMPTY "  Battery empty", false);
            lv_obj_set_style_text_font(heading, app_theme_large_font(), 0);
            lv_obj_set_style_text_color(heading, lv_color_hex(0xff7474), 0);
            lv_obj_align(heading, LV_ALIGN_CENTER, 0, -18);
            lv_obj_t *detail = app_theme_label(shutdown_panel, "Shutting down. Connect USB.", true);
            lv_obj_align(detail, LV_ALIGN_CENTER, 0, 23);
        }
        lv_obj_move_foreground(shutdown_panel);
        lv_obj_remove_flag(shutdown_panel, LV_OBJ_FLAG_HIDDEN);
    } else if (lv_tick_elaps(shutdown_tick) >= 1000 && media_shutdown_ready()) {
        ESP_LOGI("power", "Battery empty; entering deep sleep");
        esp_err_t err = board_sleep_until_usb();
        ESP_LOGW("power", "Deep sleep deferred: %s", esp_err_to_name(err));
        if (board_set_backlight_percent(system_brightness()) != ESP_OK) board_enable_backlight();
        shutdown_tick = lv_tick_get();
    }
    return true;
}

static void poll_desktop(lv_timer_t *timer)
{
    (void)timer;
    if (check_empty_battery()) return;
    uint32_t tick = lv_tick_get();
    if (tick - alarm_poll_tick >= 250) {
        alarm_poll_tick = tick;
        alarm_schedule_update(time(NULL), tick);
        uint8_t ringing = alarm_schedule_ringing();
        if ((ringing != 0) != alarm_presented) {
            alarm_presented = ringing != 0;
            media_set_wake_alarm(alarm_presented);
            activity_tick = tick;
            if (alarm_presented && screen_off) {
                if (board_set_backlight_percent(system_brightness()) != ESP_OK) board_enable_backlight();
                screen_off = false;
            }
        }
        alarm_ui_update_ring(ringing);
    }
    if (screen_off) {
        wake_on_key();
        return;
    }
    if (returning_home && player_ui_close()) {
        finish_player();
    }
    if (view == VIEW_HOME) {
        if (lv_tick_elaps(home_clock_tick) >= 250) update_home_clock();
        update_home_status();
    }
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        bool sample = board_button_pressed(i);
        if (sample == pressed[i]) {
            stable_samples[i] = 0;
        } else if (++stable_samples[i] == 3) {
            activity_tick = lv_tick_get();
            pressed[i] = sample;
            stable_samples[i] = 0;
            if (i == BOARD_BUTTON_SELECT) {
                if (sample) {
                    boot_pressed_at = lv_tick_get();
                    boot_press_seen = true;
                } else if (boot_press_seen) {
                    boot_press_seen = false;
                    handle_button(i, lv_tick_elaps(boot_pressed_at) >= HOLD_MS);
                }
            } else if (sample) {
                handle_button(i, false);
            }
        }
    }
    unsigned timeout = system_screen_timeout();
    if (timeout && !splash && !alarm_presented && (view == VIEW_HOME || system_ui_clock_idle()) &&
        !pressed[BOARD_BUTTON_PREVIOUS] && !pressed[BOARD_BUTTON_NEXT] && !pressed[BOARD_BUTTON_SELECT] &&
        lv_tick_elaps(activity_tick) >= timeout * 1000U && board_set_backlight_percent(0) == ESP_OK) {
        screen_off = true;
    }
}

static void create_clock_icon(lv_obj_t *tile)
{
    lv_obj_t *dial = lv_obj_create(tile);
    lv_obj_remove_style_all(dial);
    lv_obj_remove_flag(dial, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(dial, 29, 29);
    lv_obj_set_style_radius(dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_outline_width(dial, 2, 0);
    lv_obj_set_style_outline_color(dial, lv_color_white(), 0);
    lv_obj_center(dial);

    static const lv_point_precise_t points[] = {{14, 6}, {14, 14}, {21, 17}};
    lv_obj_t *hands = lv_line_create(dial);
    lv_line_set_points(hands, points, sizeof(points) / sizeof(points[0]));
    lv_obj_set_size(hands, 29, 29);
    lv_obj_center(hands);
    lv_obj_set_style_line_width(hands, 3, 0);
    lv_obj_set_style_line_color(hands, lv_color_white(), 0);
    lv_obj_set_style_line_rounded(hands, true, 0);
}

static void create_device_icon(lv_obj_t *tile)
{
    lv_obj_t *shadow = lv_image_create(tile);
    lv_image_set_src(shadow, &device_icon);
    lv_obj_set_style_image_recolor(shadow, lv_color_hex(0x17314f), 0);
    lv_obj_set_style_image_recolor_opa(shadow, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(shadow, LV_OPA_40, 0);
    lv_obj_align(shadow, LV_ALIGN_CENTER, 0, 1);

    lv_obj_t *logo = lv_image_create(tile);
    lv_image_set_src(logo, &device_icon);
    lv_obj_set_style_image_recolor(logo, lv_color_white(), 0);
    lv_obj_set_style_image_recolor_opa(logo, LV_OPA_COVER, 0);
    lv_obj_center(logo);
}

static void create_card(unsigned i)
{
    lv_obj_t *card = lv_obj_create(home);
    cards[i] = card;
    lv_obj_remove_style_all(card);
    lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    unsigned slot = i % APPS_PER_PAGE;
    lv_obj_set_size(card, CARD_WIDTH, CARD_HEIGHT);
    lv_obj_align(card, LV_ALIGN_TOP_LEFT, 9 + (slot % 4) * 76, CARD_FIRST_Y + (slot / 4) * CARD_ROW_PITCH);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x23354b), 0);
    lv_obj_set_style_radius(card, 13, 0);
    lv_obj_set_style_outline_width(card, 2, 0);
    lv_obj_set_style_outline_pad(card, 1, 0);
    lv_obj_set_style_outline_color(card, lv_color_hex(0x9ee8ff), 0);

    lv_obj_t *tile = app_theme_tile(card, apps[i].symbol, apps[i].top, apps[i].bottom);
    lv_obj_align(tile, LV_ALIGN_TOP_MID, 0, CARD_ICON_Y);
    if (apps[i].view == VIEW_CLOCK) create_clock_icon(tile);
    if (apps[i].view == VIEW_UTILITY && apps[i].page == UTILITY_ABOUT) create_device_icon(tile);
    lv_obj_t *name = app_theme_label(card, "", false);
    card_names[i] = name;
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_width(name, CARD_WIDTH);
    lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(name, LV_ALIGN_TOP_MID, 0, CARD_LABEL_Y);
}

static void splash_frame(lv_timer_t *timer)
{
    uint32_t elapsed = lv_tick_elaps(splash_tick);
    if (elapsed >= 750) {
        lv_obj_delete(splash);
        splash = NULL;
        activity_tick = lv_tick_get();
        lv_timer_delete(timer);
    } else {
        lv_bar_set_value(splash_progress, elapsed * 100 / 750, LV_ANIM_OFF);
    }
}

static void show_splash(void)
{
    splash = lv_obj_create(home);
    lv_obj_remove_style_all(splash);
    lv_obj_remove_flag(splash, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(splash, lv_pct(100), lv_pct(100));
    lv_obj_center(splash);
    lv_obj_set_style_bg_color(splash, lv_color_hex(app_theme_background()), 0);
    lv_obj_set_style_bg_opa(splash, LV_OPA_COVER, 0);
    lv_obj_t *brand = app_theme_label(splash, "OLIGHKER", false);
    lv_obj_set_style_text_font(brand, app_theme_large_font(), 0);
    lv_obj_align(brand, LV_ALIGN_CENTER, 0, -12);
    splash_progress = lv_bar_create(splash);
    lv_obj_set_size(splash_progress, 108, 4);
    lv_obj_align(splash_progress, LV_ALIGN_CENTER, 0, 25);
    lv_obj_set_style_bg_color(splash_progress, lv_color_hex(APP_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(splash_progress, lv_color_hex(0x5ed5ef), LV_PART_INDICATOR);
    splash_tick = lv_tick_get();
    lv_timer_create(splash_frame, 30, NULL);
}

static void create_status_bar(void)
{
    lv_obj_t *status_bar = lv_obj_create(home);
    lv_obj_remove_style_all(status_bar);
    lv_obj_remove_flag(status_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(status_bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(status_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(status_bar, 4, 0);
    lv_obj_align(status_bar, LV_ALIGN_TOP_RIGHT, -14, 13);

    alarm_status = app_theme_label(status_bar, LV_SYMBOL_BELL, false);
    lv_obj_set_style_text_color(alarm_status, lv_color_hex(0xfbc880), 0);
    lv_obj_add_flag(alarm_status, LV_OBJ_FLAG_HIDDEN);
    tf_label = app_theme_label(status_bar, LV_SYMBOL_SD_CARD, false);
    wifi_label = app_theme_label(status_bar, LV_SYMBOL_WIFI, false);
    lv_obj_add_flag(wifi_label, LV_OBJ_FLAG_HIDDEN);
    power_label = app_theme_label(status_bar, "--", false);
}

void desktop_ui_start(void)
{
    alarm_schedule_start();
    player_ui_start();
    lights_ui_start();
    utility_ui_start();
    system_ui_start();
    weather_ui_start();
    home = lv_screen_active();
    app_theme_screen(home);

    home_clock = app_theme_label(home, "", false);
    lv_obj_align(home_clock, LV_ALIGN_TOP_LEFT, 14, 10);
    create_status_bar();

    for (unsigned i = 0; i < APP_COUNT; ++i) {
        create_card(i);
    }
    home_hint = app_theme_toolbar(home, "");

    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        pressed[i] = board_button_pressed(i);
    }
    show_focus();
    update_home_clock();
    update_home_status();
    activity_tick = lv_tick_get();
    show_splash();
    lv_timer_create(poll_desktop, 10, NULL);
}
