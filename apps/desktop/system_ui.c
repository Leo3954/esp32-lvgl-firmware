#include "system_ui.h"
#include "app_theme.h"
#include "clock_face.h"
#include "network_service.h"
#include "system_settings.h"
#include <stdio.h>
#include <string.h>

extern const lv_font_t desktop_hans_font;

typedef enum { VIEW_SETTINGS, VIEW_NETWORK, VIEW_CLOCK, VIEW_ZONES, VIEW_LANGUAGE } system_view_t;
enum { ROWS = 7, NETWORK_ROW = 6 };
static const struct {
    const char *en, *zh, *symbol;
    setting_key_t key;
    unsigned choices;
    uint32_t accent;
} items[] = {
    {"Brightness", "亮度", LV_SYMBOL_EYE_OPEN, SETTING_BRIGHTNESS, 5, 0xffc589},
    {"Theme", "主题", LV_SYMBOL_TINT, SETTING_THEME, 2, 0x8eeacb},
    {"Language", "语言", LV_SYMBOL_KEYBOARD, SETTING_LANGUAGE, 2, 0xd8baff},
    {"Time zone", "时区", LV_SYMBOL_GPS, SETTING_ZONE, 3, 0x9fe0ff},
    {"Screen off", "息屏", LV_SYMBOL_POWER, SETTING_TIMEOUT, 4, 0xffadbc},
    {"Clock face", "表盘", LV_SYMBOL_BELL, SETTING_CLOCK_FACE, CLOCK_FACE_COUNT, 0xfad3a2},
    {"Wi-Fi network", "无线网络", LV_SYMBOL_WIFI, SETTING_COUNT, 0, 0x8cefe4},
};

static lv_obj_t *screen, *title, *rows[ROWS], *value, *detail, *hint;
static lv_obj_t *settings_panel;
static struct { lv_obj_t *card, *name, *setting, *arrow; } settings_rows[ROWS];
static net_state_t settings_network_state;
static lv_obj_t *clock_panel, *face_caption;
static system_view_t view;
static unsigned focus;
static unsigned zone_focus;
static unsigned language_choice;
static bool editing;
static unsigned field;
static struct tm draft;
static const char *feedback;
static time_t last_second;
static net_status_t last_network;
static bool setup_selected = true;

static bool in_setup(net_state_t state)
{
    return state == NET_SETUP || state == NET_SETUP_TEST || state == NET_SETUP_FAILED;
}

static void show_rows(bool show)
{
    lv_obj_add_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < ROWS; ++i) lv_obj_set_flag(rows[i], LV_OBJ_FLAG_HIDDEN, !show);
    lv_obj_set_flag(value, LV_OBJ_FLAG_HIDDEN, show);
    lv_obj_set_flag(detail, LV_OBJ_FLAG_HIDDEN, show);
    lv_obj_add_flag(clock_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(face_caption, LV_OBJ_FLAG_HIDDEN);
}

static const char *setting_value(setting_key_t key, char *out, size_t size)
{
    unsigned selected = system_setting_get(key);
    switch (key) {
    case SETTING_BRIGHTNESS: snprintf(out, size, "%u%%", system_brightness()); return out;
    case SETTING_THEME: return selected ? "Forest" : "Ocean";
    case SETTING_LANGUAGE: return selected ? "中文" : "English";
    case SETTING_ZONE: return system_zone_name(selected);
    case SETTING_TIMEOUT:
        if (!selected) return "Never";
        snprintf(out, size, "%u s", system_screen_timeout());
        return out;
    case SETTING_CLOCK_FACE: return clock_face_name(selected);
    default: return "";
    }
}

static void update_settings_network(void)
{
    settings_network_state = network_status().state;
    const char *text = settings_network_state == NET_ONLINE ? "Online" :
                       settings_network_state == NET_CONNECTING ? "Joining" :
                       settings_network_state == NET_NO_NETWORK ? "Set up" : "Offline";
    lv_obj_set_style_text_color(settings_rows[NETWORK_ROW].setting,
                               lv_color_hex(settings_network_state == NET_ONLINE ? 0x9cf4c8 : APP_MUTED), 0);
    lv_label_set_text(settings_rows[NETWORK_ROW].setting, text);
}

static void refresh_settings(void)
{
    app_theme_screen(screen);
    show_rows(true);
    lv_obj_remove_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
    app_theme_localize(title, LV_SYMBOL_SETTINGS "  Settings", "设置");
    for (unsigned i = 0; i < ROWS; ++i) {
        lv_obj_add_flag(rows[i], LV_OBJ_FLAG_HIDDEN);
        uint32_t accent = items[i].accent;
        bool selected = i == focus;
        lv_obj_set_style_bg_color(settings_rows[i].card, lv_color_hex(selected ? 0x293e55 : APP_SURFACE), 0);
        lv_obj_set_style_border_color(settings_rows[i].card, lv_color_hex(selected ? accent : APP_BORDER), 0);
        lv_obj_set_style_text_color(settings_rows[i].arrow, lv_color_hex(selected ? accent : APP_MUTED), 0);
        app_theme_localize(settings_rows[i].name, items[i].en, items[i].zh);
        if (i < NETWORK_ROW) {
            char out[16];
            const char *setting = setting_value(items[i].key, out, sizeof(out));
            if (items[i].key == SETTING_LANGUAGE && system_setting_get(SETTING_LANGUAGE)) {
                app_theme_localize(settings_rows[i].setting, "Chinese", setting);
            } else {
                lv_obj_set_style_text_font(settings_rows[i].setting, LV_FONT_DEFAULT, 0);
                lv_label_set_text(settings_rows[i].setting, setting);
            }
        }
    }
    update_settings_network();
    if (feedback) lv_label_set_text(hint, feedback);
    else {
        lv_obj_set_style_text_font(hint, LV_FONT_DEFAULT, 0);
        app_theme_localize(hint, "VOL+/-: Select    BOOT: Change", "音量键选择    短按确认");
    }
}

static void refresh_network(net_status_t status)
{
    show_rows(false);
    lv_obj_set_style_text_color(value, lv_color_hex(status.state == NET_ONLINE ? 0x83e8b7 : 0x91d8ff), 0);
    app_theme_localize(title, "Wi-Fi network", "无线网络");
    if (in_setup(status.state)) {
        lv_label_set_text(value, status.state == NET_SETUP_TEST ? "Connecting" : "Wi-Fi setup");
        lv_label_set_text_fmt(detail, "Join %s\nPassword: %s\nOpen http://192.168.4.1\n%s", status.access_point,
                              status.setup_key, status.state == NET_SETUP_FAILED ? "Join failed. Check credentials." :
                              status.state == NET_SETUP_TEST ? "Testing the new network..." : "Open the phone sign-in page.");
        lv_label_set_text(hint, "BOOT: Cancel    Hold BOOT: Settings");
    } else {
        const char *state = status.state == NET_ONLINE ? "Online" : status.state == NET_CONNECTING ? "Joining" :
                            status.state == NET_STARTING ? "Starting" : status.state == NET_ERROR ? "Wi-Fi error" : "Offline";
        lv_label_set_text(value, state);
        const char *network = status.ssid[0] ? status.ssid : status.state == NET_CONNECTING ? "Scanning saved Wi-Fi" :
                              status.saved_count ? "Saved networks unavailable" : "No saved network";
        lv_label_set_text_fmt(detail, "%.32s  %s\nSaved: %u  |  VOL+/-: Choose\n> %s", network, status.ip,
                              (unsigned)status.saved_count, setup_selected ? "Set up with phone" : "Reconnect saved network");
        lv_label_set_text(hint, feedback ? feedback : "BOOT: Run    Hold BOOT: Settings");
    }
}

static void refresh_zones(void)
{
    show_rows(true);
    app_theme_localize(title, "Time zone / Country and city", "时区");
    unsigned first = zone_focus / ROWS * ROWS;
    for (unsigned i = 0; i < ROWS; ++i) {
        unsigned zone = first + i;
        lv_obj_set_style_text_font(rows[i], app_theme_text_font(), 0);
        if (zone < system_zone_count()) {
            lv_label_set_text_fmt(rows[i], "%s%s", zone == system_setting_get(SETTING_ZONE) ? LV_SYMBOL_OK " " : "",
                                  system_zone_name(zone));
        } else {
            lv_label_set_text(rows[i], "");
        }
        lv_obj_set_style_bg_opa(rows[i], zone == zone_focus ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    lv_obj_set_style_text_font(hint, LV_FONT_DEFAULT, 0);
    lv_label_set_text_fmt(hint, "%u/%u   VOL+/-: Browse   BOOT: Save", zone_focus + 1, system_zone_count());
}

static void refresh_language(void)
{
    show_rows(true);
    app_theme_localize(title, "Language", "语言");
    for (unsigned i = 0; i < ROWS; ++i) {
        lv_obj_set_flag(rows[i], LV_OBJ_FLAG_HIDDEN, i >= 2);
        lv_obj_set_style_bg_opa(rows[i], i == language_choice ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    lv_obj_set_style_text_font(rows[0], app_theme_text_font(), 0);
    lv_label_set_text(rows[0], "English");
    lv_obj_set_style_text_font(rows[1], &desktop_hans_font, 0);
    lv_label_set_text(rows[1], "中文");
    lv_obj_set_style_text_font(hint, LV_FONT_DEFAULT, 0);
    if (feedback) lv_label_set_text(hint, feedback);
    else app_theme_localize(hint, "VOL+/-: Select   BOOT: Save", "音量键选择    短按保存");
}

static void refresh_clock(void)
{
    show_rows(false);
    lv_obj_set_style_text_font(hint, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_font(detail, app_theme_text_font(), 0);
    app_theme_localize(title, "Clock", "时钟");
    time_t now = time(NULL);
    struct tm local = {0};
    localtime_r(&now, &local);
    if (editing) {
        lv_obj_set_style_text_color(value, lv_color_hex(0xf9b976), 0);
        static const char *const fields[] = { "Year", "Month", "Day", "Hour", "Minute" };
        lv_label_set_text_fmt(value, "%02d:%02d", draft.tm_hour, draft.tm_min);
        lv_label_set_text_fmt(detail, "%04d-%02d-%02d\nSetting: %s", draft.tm_year + 1900,
                              draft.tm_mon + 1, draft.tm_mday, fields[field]);
        lv_label_set_text(hint, "VOL+/-: Adjust    BOOT: Next / Save");
    } else if (!system_clock_valid(now)) {
        lv_obj_set_style_text_color(value, lv_color_hex(APP_MUTED), 0);
        lv_label_set_text(value, "--:--");
        if (network_status().state == NET_ONLINE) {
            app_theme_localize(detail, "Wi-Fi connected\nSynchronizing clock", "无线网络已连接\n正在校时");
            lv_label_set_text(hint, "VOL+: Retry sync    BOOT: Set time");
        } else {
            app_theme_localize(detail, "Connect Wi-Fi\nor set the time manually", "联网校时\n也可手动设置时间");
            lv_label_set_text(hint, "BOOT: Set time    Hold BOOT: Home");
        }
    } else {
        unsigned face = system_setting_get(SETTING_CLOCK_FACE);
        lv_obj_add_flag(value, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(detail, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(clock_panel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(face_caption, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_fmt(face_caption, "%s  %u/%u", clock_face_name(face), face + 1, CLOCK_FACE_COUNT);
        clock_face_show(face, &local, system_zone_name(system_setting_get(SETTING_ZONE)));
        lv_label_set_text(hint, feedback ? feedback : "VOL+/-: Face    BOOT: Set time");
    }
}

static int wrap(int value, int minimum, int maximum)
{
    return value > maximum ? minimum : value < minimum ? maximum : value;
}

static int month_days(void)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int year = draft.tm_year + 1900;
    return days[draft.tm_mon] + (draft.tm_mon == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static void clock_button(board_button_t button)
{
    if (!editing) {
        if (button == BOARD_BUTTON_SELECT) {
            time_t now = time(NULL);
            draft = (struct tm){ .tm_year = 126, .tm_mon = 0, .tm_mday = 1, .tm_hour = 12 };
            if (system_clock_valid(now)) localtime_r(&now, &draft);
            field = 0;
            editing = true;
        } else if (button == BOARD_BUTTON_PREVIOUS && network_status().state == NET_ONLINE &&
                   !system_clock_valid(time(NULL))) {
            network_request_time_sync();
        } else {
            unsigned step = button == BOARD_BUTTON_PREVIOUS ? CLOCK_FACE_COUNT - 1 : 1;
            unsigned next = (system_setting_get(SETTING_CLOCK_FACE) + step) % CLOCK_FACE_COUNT;
            bool saved = system_setting_set(SETTING_CLOCK_FACE, next);
            if (!saved) feedback = "Face changed for this boot only";
        }
    } else if (button == BOARD_BUTTON_SELECT) {
        if (++field == 5) {
            draft.tm_sec = 0;
            feedback = system_clock_set_local(&draft) ? "Time saved for this session" : "Could not set time";
            editing = false;
        }
    } else {
        int step = button == BOARD_BUTTON_PREVIOUS ? 1 : -1;
        switch (field) {
        case 0: draft.tm_year = wrap(draft.tm_year + step, 120, 199); break;
        case 1: draft.tm_mon = wrap(draft.tm_mon + step, 0, 11); break;
        case 2: draft.tm_mday = wrap(draft.tm_mday + step, 1, month_days()); break;
        case 3: draft.tm_hour = wrap(draft.tm_hour + step, 0, 23); break;
        case 4: draft.tm_min = wrap(draft.tm_min + step, 0, 59); break;
        }
        if (draft.tm_mday > month_days()) draft.tm_mday = month_days();
    }
    refresh_clock();
}

void system_ui_button(board_button_t button)
{
    feedback = NULL;
    if (view == VIEW_CLOCK) {
        clock_button(button);
    } else if (view == VIEW_LANGUAGE) {
        if (button != BOARD_BUTTON_SELECT) {
            language_choice ^= 1;
            refresh_language();
        } else if (system_setting_set(SETTING_LANGUAGE, language_choice)) {
            view = VIEW_SETTINGS;
            refresh_settings();
            app_theme_localize(hint, "Language saved", "语言已保存");
        } else {
            feedback = "Save failed. BOOT: Retry";
            refresh_language();
        }
    } else if (view == VIEW_ZONES) {
        if (button == BOARD_BUTTON_SELECT) {
            if (!system_setting_set(SETTING_ZONE, zone_focus)) feedback = "Time zone changed for this boot only";
            view = VIEW_SETTINGS;
            refresh_settings();
        } else {
            unsigned size = system_zone_count();
            zone_focus = button == BOARD_BUTTON_PREVIOUS ? (zone_focus + size - 1) % size : (zone_focus + 1) % size;
            refresh_zones();
        }
    } else if (view == VIEW_NETWORK) {
        net_status_t status = network_status();
        if (button == BOARD_BUTTON_SELECT) {
            bool accepted = in_setup(status.state) ? network_cancel_setup() :
                            setup_selected ? network_begin_setup() : network_reconnect();
            if (!accepted) feedback = "Wi-Fi service unavailable";
        } else if (!in_setup(status.state)) {
            setup_selected = !setup_selected;
        }
        refresh_network(status);
    } else if (button == BOARD_BUTTON_SELECT) {
        if (focus == NETWORK_ROW) {
            setup_selected = true;
            view = VIEW_NETWORK;
            last_network = network_status();
            refresh_network(last_network);
            return;
        }
        setting_key_t key = items[focus].key;
        if (key == SETTING_LANGUAGE) {
            language_choice = system_setting_get(key);
            view = VIEW_LANGUAGE;
            refresh_language();
            return;
        }
        if (key == SETTING_ZONE) {
            zone_focus = system_setting_get(SETTING_ZONE);
            view = VIEW_ZONES;
            refresh_zones();
            return;
        }
        unsigned value = (system_setting_get(key) + 1) % items[focus].choices;
        if (key == SETTING_BRIGHTNESS && board_set_backlight_percent(system_brightness_for_level(value)) != ESP_OK) {
            feedback = "Backlight adjustment failed";
        } else if (!system_setting_set(key, value)) {
            feedback = "Setting changed for this boot only";
        }
        refresh_settings();
    } else {
        focus = button == BOARD_BUTTON_PREVIOUS ? (focus + ROWS - 1) % ROWS : (focus + 1) % ROWS;
        refresh_settings();
    }
}

bool system_ui_close(void)
{
    if (view == VIEW_NETWORK || view == VIEW_ZONES || view == VIEW_LANGUAGE || (view == VIEW_CLOCK && editing)) {
        feedback = NULL;
        if (view != VIEW_CLOCK) {
            view = VIEW_SETTINGS;
            refresh_settings();
        } else {
            editing = false;
            refresh_clock();
        }
        return false;
    }
    return true;
}

bool system_ui_clock_idle(void)
{
    return view == VIEW_CLOCK && !editing && lv_screen_active() == screen;
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (lv_screen_active() != screen) return;
    if (view == VIEW_SETTINGS && network_status().state != settings_network_state) {
        update_settings_network();
    } else if (view == VIEW_CLOCK && !editing) {
        time_t now = time(NULL);
        if (now != last_second) {
            last_second = now;
            refresh_clock();
        }
    } else if (view == VIEW_NETWORK) {
        net_status_t status = network_status();
        if (memcmp(&status, &last_network, sizeof(status)) != 0) {
            last_network = status;
            feedback = NULL;
            refresh_network(status);
        }
    }
}

static lv_obj_t *settings_box(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(box, width, height);
    lv_obj_set_style_radius(box, radius, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    return box;
}

static void create_settings_panel(void)
{
    settings_panel = settings_box(screen, 294, 170, 0, APP_BG);
    lv_obj_set_style_bg_opa(settings_panel, LV_OPA_TRANSP, 0);
    lv_obj_align(settings_panel, LV_ALIGN_TOP_MID, 0, 34);
    lv_obj_add_flag(settings_panel, LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < ROWS; ++i) {
        lv_obj_t *card = settings_box(settings_panel, 294, 22, 6, APP_SURFACE);
        settings_rows[i].card = card;
        lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 24 * i);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_t *tile = settings_box(card, 22, 17, 4, 0x263b50);
        lv_obj_align(tile, LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_t *glyph = app_theme_label(tile, items[i].symbol, false);
        lv_obj_set_style_text_font(glyph, LV_FONT_DEFAULT, 0);
        lv_obj_set_style_text_color(glyph, lv_color_hex(items[i].accent), 0);
        lv_obj_center(glyph);

        settings_rows[i].name = app_theme_label(card, "", false);
        lv_obj_align(settings_rows[i].name, LV_ALIGN_LEFT_MID, 32, 0);
        settings_rows[i].setting = app_theme_label(card, "", true);
        lv_obj_set_width(settings_rows[i].setting, 134);
        lv_obj_set_style_text_align(settings_rows[i].setting, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(settings_rows[i].setting, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(settings_rows[i].setting, LV_ALIGN_RIGHT_MID, -25, 0);
        settings_rows[i].arrow = app_theme_label(card, LV_SYMBOL_RIGHT, true);
        lv_obj_set_style_text_font(settings_rows[i].arrow, LV_FONT_DEFAULT, 0);
        lv_obj_align(settings_rows[i].arrow, LV_ALIGN_RIGHT_MID, -7, 0);
    }
}

void system_ui_start(void)
{
    screen = lv_obj_create(NULL);
    app_theme_screen(screen);
    title = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 15, 13);
    create_settings_panel();
    for (unsigned i = 0; i < ROWS; ++i) {
        rows[i] = app_theme_label(screen, "", false);
        lv_obj_set_size(rows[i], 288, 23);
        lv_label_set_long_mode(rows[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_pad_left(rows[i], 8, 0);
        lv_obj_set_style_pad_top(rows[i], 2, 0);
        lv_obj_set_style_radius(rows[i], 5, 0);
        lv_obj_set_style_bg_color(rows[i], lv_color_hex(APP_FOCUS), 0);
        lv_obj_align(rows[i], LV_ALIGN_TOP_MID, 0, 32 + i * 24);
    }
    value = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(value, app_theme_large_font(), 0);
    lv_obj_align(value, LV_ALIGN_TOP_MID, 0, 48);
    detail = app_theme_label(screen, "", true);
    lv_obj_set_width(detail, 290);
    lv_obj_set_style_text_align(detail, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(detail, 4, 0);
    lv_obj_align(detail, LV_ALIGN_TOP_MID, 0, 109);
    clock_panel = clock_face_create(screen);
    face_caption = app_theme_label(screen, "", true);
    lv_obj_align(face_caption, LV_ALIGN_TOP_RIGHT, -16, 14);
    hint = app_theme_toolbar(screen, "");
    lv_timer_create(tick, 200, NULL);
}

void system_ui_open_settings(void)
{
    view = VIEW_SETTINGS;
    feedback = NULL;
    refresh_settings();
    lv_screen_load(screen);
}

void system_ui_open_clock(void)
{
    view = VIEW_CLOCK;
    feedback = NULL;
    editing = false;
    app_theme_screen(screen);
    refresh_clock();
    lv_screen_load(screen);
}
