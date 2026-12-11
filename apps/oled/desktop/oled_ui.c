#include "desktop_ui.h"
#include "alarm_schedule.h"
#include "board.h"
#include "board_rgb.h"
#include "lvgl.h"
#include "media.h"
#include "music_font.h"
#include "network_service.h"
#include "power_monitor.h"
#include "system_settings.h"
#include <stdio.h>
#include <string.h>

typedef enum { CLOCK, MENU, MUSIC, RECORD, ALARM, ALARM_EDIT, WIFI, POWER, DISPLAY, ZONE, SET_CLOCK } page_t;
enum { WIDTH = 128, TRACK_LEVELS = 12, HOLD_MS = 650 };
static const struct { page_t page; const char *name; const char *symbol; } menu[] = {
    {MUSIC, "Music", LV_SYMBOL_AUDIO}, {RECORD, "Recorder", LV_SYMBOL_EDIT},
    {ALARM, "Alarm", LV_SYMBOL_BELL}, {WIFI, "Wi-Fi", LV_SYMBOL_WIFI},
    {POWER, "Battery", LV_SYMBOL_BATTERY_FULL}, {DISPLAY, "Display", LV_SYMBOL_EYE_OPEN},
    {ZONE, "Time zone", LV_SYMBOL_GPS}, {SET_CLOCK, "Set clock", LV_SYMBOL_SETTINGS},
};
enum { MENU_COUNT = sizeof(menu) / sizeof(menu[0]) };
static const char *const repeat_names[] = {"Once", "Daily", "Weekdays", "Weekend"};
static const uint8_t repeat_days[] = {0, 0x7f, 0x3e, 0x41};
static lv_obj_t *header, *line, *sub, *footer, *large, *bars[TRACK_LEVELS];
static lv_font_t filename_font;
static page_t page;
static unsigned menu_index, alarm_index, field, repeat_index, display_item, zone_choice;
static size_t track = 1, recording;
static alarm_config_t draft;
static struct tm clock_draft;
static bool clear_alarm, editing_new, recording_menu, screen_off, shutting_down;
static unsigned record_action;
static bool pressed[BOARD_BUTTON_COUNT];
static unsigned debounce[BOARD_BUTTON_COUNT];
static uint32_t held_since, activity, shutdown_at, alarm_sample, visual_sample;
static unsigned level_history[TRACK_LEVELS];
static uint8_t ringing;
static const char *notice;

static unsigned step(unsigned value, unsigned count, bool next)
{
    return count ? (value + (next ? 1 : count - 1)) % count : 0;
}

static void label_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

static void set_font(lv_obj_t *label, const lv_font_t *font)
{
    if (lv_obj_get_style_text_font(label, 0) != font) lv_obj_set_style_text_font(label, font, 0);
}

static void visible(lv_obj_t *obj, bool show)
{
    lv_obj_set_flag(obj, LV_OBJ_FLAG_HIDDEN, !show);
}

static void show(const char *title, const char *middle, const char *detail, const char *hint)
{
    label_text(header, title);
    label_text(line, middle);
    label_text(sub, detail);
    label_text(footer, notice ? notice : hint);
}

static const char *media_error(media_state_t state)
{
    switch (state) {
    case MEDIA_SCANNING: return "Reading TF card";
    case MEDIA_CARD_ERROR: return "Insert FAT32 TF";
    case MEDIA_LIST_ERROR: return "TF folder error";
    case MEDIA_OFFLINE: return "Media unavailable";
    case MEDIA_UNSUPPORTED: return "Unsupported file";
    case MEDIA_READ_ERROR: return "TF read failed";
    case MEDIA_AUDIO_ERROR: return "Audio error";
    case MEDIA_MIC_ERROR: return "Microphone error";
    case MEDIA_WRITE_ERROR: return "Could not save";
    case MEDIA_RECORD_LIMIT: return "Recording limit";
    case MEDIA_DELETE_ERROR: return "Could not delete";
    default: return NULL;
    }
}

static void refresh_music(media_state_t state)
{
    static const char *const modes[] = {"List loop", "Repeat one", "Shuffle", "Play once"};
    char info[28], heading[24];
    if (state == MEDIA_PLAYING) {
        unsigned seconds = media_audio_seconds();
        snprintf(heading, sizeof(heading), LV_SYMBOL_PLAY " %02u:%02u %u%%", seconds / 60, seconds % 60, media_volume());
        show(heading, media_title(media_current_track()), "", "BOOT: Stop");
        return;
    }
    size_t count = media_count();
    if (track > count) track = 0;
    const char *error = media_error(state);
    if (!track) {
        show("Music", "Playback mode", error ? error : modes[media_play_mode()], "BOOT: Change");
        return;
    }
    snprintf(info, sizeof(info), "%u/%u", (unsigned)track, (unsigned)count);
    show("Music", media_title(track - 1), error ? error : info, "BOOT: Play");
}

static void refresh_record(media_state_t state)
{
    char detail[28], title[28];
    if (state == MEDIA_RECORDING || state == MEDIA_PLAYING) {
        unsigned seconds = media_audio_seconds();
        snprintf(detail, sizeof(detail), "%02u:%02u", seconds / 60, seconds % 60);
        show(state == MEDIA_RECORDING ? "Recording" : "Playing memo", detail, "",
             state == MEDIA_RECORDING ? "BOOT: Save" : "BOOT: Stop");
        return;
    }
    size_t count = media_recording_count();
    if (recording > count) { recording = 0; recording_menu = false; }
    const char *error = media_error(state);
    if (!recording) {
        show("Recorder", "New recording", error ? error : count ? "WAV / 16 kHz" : "No memos yet", "BOOT: Record");
        return;
    }
    snprintf(title, sizeof(title), "REC%04u.WAV", media_recording_at(recording - 1));
    if (recording_menu) {
        static const char *const actions[] = {"Play", "Delete", "Confirm delete"};
        show(title, actions[record_action], error ? error : "", "BOOT: Select");
    } else {
        snprintf(detail, sizeof(detail), "%u/%u", (unsigned)recording, (unsigned)count);
        show("Recorder", title, error ? error : detail, "BOOT: Options");
    }
}

static void refresh(void)
{
    const media_state_t state = media_state();
    const bool wave = (page == MUSIC || page == RECORD) &&
                      (state == MEDIA_PLAYING || state == MEDIA_RECORDING) && !ringing && !shutting_down;
    const bool clock = page == CLOCK && !ringing && !shutting_down;
    visible(large, clock);
    visible(line, !clock);
    visible(sub, !wave && !clock);
    for (unsigned i = 0; i < TRACK_LEVELS; ++i) visible(bars[i], wave);
    bool filename = page == MUSIC && (state == MEDIA_PLAYING || (track && media_count())) &&
                    !ringing && !shutting_down;
    set_font(line, filename ? &filename_font : &lv_font_montserrat_14);
    lv_text_align_t alignment = filename ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER;
    if (lv_obj_get_style_text_align(line, 0) != alignment) lv_obj_set_style_text_align(line, alignment, 0);

    char a[44], b[44], heading[40];
    const power_status_t p = power_monitor_status();
    const net_status_t n = network_status();
    time_t now = time(NULL);
    struct tm local;
    bool valid = system_clock_valid(now) && localtime_r(&now, &local);
    if (shutting_down) {
        show("Battery empty", "Shutting down", "Connect USB", "");
    } else if (ringing) {
        if (valid) strftime(a, sizeof(a), "%H:%M", &local);
        else strcpy(a, "--:--");
        show(LV_SYMBOL_BELL " Alarm", a, "VOL+: Snooze", "BOOT: Stop");
    } else switch (page) {
    case CLOCK:
        snprintf(heading, sizeof(heading), "%s%s%s", alarm_schedule_armed() ? LV_SYMBOL_BELL " " : "",
                 n.state == NET_ONLINE ? LV_SYMBOL_WIFI " " : "",
                 p.source == POWER_CHARGING ? LV_SYMBOL_CHARGE : "");
        if (p.estimate_valid) {
            size_t len = strlen(heading);
            snprintf(heading + len, sizeof(heading) - len, " %u%%", p.percent);
        }
        if (valid) {
            strftime(a, sizeof(a), "%H:%M", &local);
            strftime(b, sizeof(b), "%a %m-%d", &local);
        } else {
            strcpy(a, "--:--");
            strcpy(b, "Awaiting sync");
        }
        label_text(large, a);
        show(heading, "", "", b);
        break;
    case MENU:
        snprintf(heading, sizeof(heading), "Apps %u/%u", menu_index + 1, MENU_COUNT);
        snprintf(a, sizeof(a), "%s  %s", menu[menu_index].symbol, menu[menu_index].name);
        show(heading, a, "", "VOL: Browse");
        break;
    case MUSIC: refresh_music(state); break;
    case RECORD: refresh_record(state); break;
    case ALARM: {
        const alarm_config_t *alarm = alarm_schedule_get(alarm_index);
        snprintf(heading, sizeof(heading), "Alarm %u/%u", alarm_index + 1, ALARM_SLOTS);
        if (alarm->used) snprintf(a, sizeof(a), "%02u:%02u   %s", alarm->hour, alarm->minute, alarm->enabled ? "On" : "Off");
        else strcpy(a, "Empty slot");
        show(heading, a, "VOL: Switch slot", "BOOT: Edit");
        break;
    }
    case ALARM_EDIT:
        snprintf(a, sizeof(a), "%02u:%02u", draft.hour, draft.minute);
        if (field == 0) strcpy(b, "Hour");
        else if (field == 1) strcpy(b, "Minute");
        else if (field == 2) snprintf(b, sizeof(b), "%s", repeat_index < 4 ? repeat_names[repeat_index] : "Custom");
        else snprintf(b, sizeof(b), "%s", clear_alarm ? "Remove alarm" : draft.enabled ? "Enabled" : "Disabled");
        show("Edit alarm", a, b, field == 3 ? "BOOT: Save" : "BOOT: Next");
        break;
    case WIFI:
        if (n.state == NET_SETUP || n.state == NET_SETUP_TEST || n.state == NET_SETUP_FAILED) {
            snprintf(a, sizeof(a), "%s", n.access_point);
            snprintf(b, sizeof(b), "%s", n.state == NET_SETUP_FAILED ? "Join failed" : n.setup_key);
            show("Phone setup", a, b, n.state == NET_SETUP_TEST ? "Connecting..." : "192.168.4.1");
        } else if (n.state == NET_ONLINE) {
            show("Wi-Fi online", n.ssid, n.ip, "BOOT: Add Wi-Fi");
        } else {
            snprintf(a, sizeof(a), "%s", n.state == NET_CONNECTING ? "Joining..." : "Offline");
            snprintf(b, sizeof(b), "%u saved", n.saved_count);
            show("Wi-Fi", a, b, "BOOT: Add Wi-Fi");
        }
        break;
    case POWER:
        if (p.estimate_valid) snprintf(a, sizeof(a), "%u%%  %u mV", p.percent, p.millivolts);
        else strcpy(a, "Estimate --");
        show("Battery", a, p.source == POWER_CHARGING ? "Charging" :
             p.source == POWER_USB ? "USB power" : "Battery power", "Hold: Back");
        break;
    case DISPLAY:
        if (display_item == 0) snprintf(a, sizeof(a), "%u%%", system_brightness());
        else if (system_screen_timeout()) snprintf(a, sizeof(a), "%u s", system_screen_timeout());
        else strcpy(a, "Never");
        show("Display", display_item ? "Screen off" : "Brightness", a, "BOOT: Next item");
        break;
    case ZONE:
        show("Time zone", system_zone_name(zone_choice), "VOL: Browse", "BOOT: Save");
        break;
    case SET_CLOCK: {
        static const char *const fields[] = {"Year", "Month", "Day", "Hour", "Minute"};
        if (field < 3) snprintf(a, sizeof(a), "%04d-%02d-%02d", clock_draft.tm_year + 1900,
                                clock_draft.tm_mon + 1, clock_draft.tm_mday);
        else snprintf(a, sizeof(a), "%02d:%02d", clock_draft.tm_hour, clock_draft.tm_min);
        show("Set local time", a, fields[field], field == 4 ? "BOOT: Save" : "BOOT: Next");
        break;
    }
    }
}

static void begin_selection(void)
{
    page = menu[menu_index].page;
    if (page == MUSIC) music_font_prepare();
    if (page == RECORD) { recording = 0; recording_menu = false; }
    if (page == ZONE) zone_choice = system_setting_get(SETTING_ZONE);
    if (page == SET_CLOCK) {
        time_t now = time(NULL);
        clock_draft = (struct tm){.tm_year = 126, .tm_mday = 1, .tm_isdst = -1};
        if (system_clock_valid(now)) localtime_r(&now, &clock_draft);
        field = 0;
    }
}

static void set_clock_button(bool select, bool next)
{
    if (select) {
        if (field < 4) { ++field; return; }
        if (!system_clock_set_local(&clock_draft)) { notice = "Invalid date"; return; }
        page = CLOCK;
        return;
    }
    switch (field) {
    case 0: clock_draft.tm_year = (int)step(clock_draft.tm_year - 120, 80, next) + 120; break;
    case 1: clock_draft.tm_mon = step(clock_draft.tm_mon, 12, next); break;
    case 2: clock_draft.tm_mday = (int)step(clock_draft.tm_mday - 1, 31, next) + 1; break;
    case 3: clock_draft.tm_hour = step(clock_draft.tm_hour, 24, next); break;
    case 4: clock_draft.tm_min = step(clock_draft.tm_min, 60, next); break;
    }
}

static void alarm_button(bool select, bool next)
{
    if (page == ALARM) {
        if (!select) { alarm_index = step(alarm_index, ALARM_SLOTS, next); return; }
        draft = *alarm_schedule_get(alarm_index);
        editing_new = !draft.used;
        if (editing_new) draft = (alarm_config_t){.hour = 7, .enabled = 1, .used = 1};
        repeat_index = 0;
        while (repeat_index < 4 && repeat_days[repeat_index] != draft.days) ++repeat_index;
        field = 0;
        clear_alarm = false;
        page = ALARM_EDIT;
    } else if (select) {
        if (field < 3) { ++field; return; }
        if (!alarm_schedule_save(alarm_index, clear_alarm ? (alarm_config_t){0} : draft)) {
            notice = "Save failed";
            return;
        }
        page = ALARM;
    } else if (field == 0) draft.hour = step(draft.hour, 24, next);
    else if (field == 1) draft.minute = step(draft.minute, 60, next);
    else if (field == 2) {
        repeat_index = repeat_index < 4 ? step(repeat_index, 4, next) : (next ? 0 : 3);
        draft.days = repeat_days[repeat_index];
    } else {
        unsigned choice = step(clear_alarm ? 2 : draft.enabled ? 0 : 1, editing_new ? 2 : 3, next);
        clear_alarm = choice == 2;
        draft.enabled = choice == 0;
    }
}

static void media_button(bool select, bool next, bool held)
{
    media_state_t state = media_state();
    if (state == MEDIA_PLAYING || state == MEDIA_RECORDING) {
        if (select) media_stop();
        else if (state == MEDIA_PLAYING) media_change_volume(next ? -10 : 10);
        return;
    }
    if (held) {
        if (recording_menu && page == RECORD) recording_menu = false;
        else {
            if (page == MUSIC) {
                label_text(line, "");
                music_font_release();
            }
            page = MENU;
        }
        return;
    }
    if (page == MUSIC) {
        if (!select) track = step(track, media_count() + 1, next);
        else if (!track) media_cycle_play_mode();
        else media_play(track - 1);
    } else if (!recording_menu) {
        if (!select) recording = step(recording, media_recording_count() + 1, next);
        else if (!recording) media_record();
        else { recording_menu = true; record_action = 0; }
    } else if (!select) {
        record_action = record_action == 0 ? 1 : 0;
    } else if (record_action == 1) {
        record_action = 2;
    } else {
        unsigned number = media_recording_at(recording - 1);
        if (!record_action) media_play_recording(number);
        else media_delete_recording(number);
        recording_menu = false;
    }
}

static void button(board_button_t key, bool held)
{
    bool select = key == BOARD_BUTTON_SELECT;
    bool next = key == BOARD_BUTTON_NEXT;
    notice = NULL;
    if (ringing) {
        alarm_schedule_dismiss(key == BOARD_BUTTON_PREVIOUS, lv_tick_get());
        ringing = 0;
        media_set_wake_alarm(false);
        return;
    }
    if (page == MUSIC || page == RECORD) { media_button(select, next, held); return; }
    if (held) {
        if (page == WIFI) network_cancel_setup();
        page = page == ALARM_EDIT ? ALARM : page == MENU ? CLOCK : MENU;
        return;
    }
    switch (page) {
    case CLOCK: if (select) page = MENU; break;
    case MENU:
        if (select) begin_selection();
        else menu_index = step(menu_index, MENU_COUNT, next);
        break;
    case ALARM:
    case ALARM_EDIT: alarm_button(select, next); break;
    case WIFI:
        if (select) network_begin_setup();
        else network_reconnect();
        break;
    case DISPLAY:
        if (select) display_item ^= 1;
        else if (display_item) system_setting_set(SETTING_TIMEOUT, step(system_setting_get(SETTING_TIMEOUT), 4, next));
        else {
            unsigned level = step(system_setting_get(SETTING_BRIGHTNESS), 5, next);
            if (board_set_backlight_percent(system_brightness_for_level(level)) == ESP_OK) {
                system_setting_set(SETTING_BRIGHTNESS, level);
            }
        }
        break;
    case ZONE:
        if (!select) zone_choice = step(zone_choice, system_zone_count(), next);
        else if (!system_setting_set(SETTING_ZONE, zone_choice)) notice = "Save failed";
        else page = CLOCK;
        break;
    case SET_CLOCK: set_clock_button(select, next); break;
    default: break;
    }
}

static bool empty_battery(uint32_t ticks)
{
    power_status_t p = power_monitor_status();
    if (board_power_input_good()) {
        if (shutting_down) media_set_shutdown(false);
        shutting_down = false;
        return false;
    }
    if (!shutting_down && p.source == POWER_BATTERY && p.estimate_valid && p.percent == 0) {
        shutting_down = true;
        shutdown_at = ticks;
        notice = NULL;
        media_set_shutdown(true);
        board_set_backlight_percent(system_brightness());
        screen_off = false;
    }
    if (shutting_down && ticks - shutdown_at >= 1000 && media_shutdown_ready()) {
        board_sleep_until_usb();
        board_set_backlight_percent(system_brightness());
        shutdown_at = ticks;
    }
    return shutting_down;
}

static void poll(lv_timer_t *timer)
{
    (void)timer;
    uint32_t ticks = lv_tick_get();
    if (empty_battery(ticks)) { refresh(); return; }
    if (ticks - alarm_sample >= 200) {
        alarm_sample = ticks;
        alarm_schedule_update(time(NULL), ticks);
        uint8_t pending = alarm_schedule_ringing();
        if ((pending != 0) != (ringing != 0)) media_set_wake_alarm(pending != 0);
        if (pending && screen_off) {
            board_set_backlight_percent(system_brightness());
            screen_off = false;
            activity = ticks;
        }
        ringing = pending;
    }
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        bool raw = board_button_pressed(i);
        if (raw == pressed[i]) { debounce[i] = 0; continue; }
        if (++debounce[i] < 2) continue;
        debounce[i] = 0;
        pressed[i] = raw;
        activity = ticks;
        if (screen_off && raw) {
            board_set_backlight_percent(system_brightness());
            screen_off = false;
            held_since = 0;
        } else if (i == BOARD_BUTTON_SELECT) {
            if (raw) held_since = ticks;
            else if (held_since) {
                button(i, ticks - held_since >= HOLD_MS);
                held_since = 0;
            }
        } else if (raw) button(i, false);
    }
    unsigned timeout = system_screen_timeout();
    if (!screen_off && !ringing && timeout && (page == CLOCK || page == MENU) &&
        ticks - activity >= timeout * 1000U && board_set_backlight_percent(0) == ESP_OK) screen_off = true;
    if (screen_off) return;
    media_state_t state = media_state();
    if ((state == MEDIA_PLAYING || state == MEDIA_RECORDING) && ticks - visual_sample >= 100) {
        visual_sample = ticks;
        memmove(level_history, level_history + 1, sizeof(level_history) - sizeof(level_history[0]));
        level_history[TRACK_LEVELS - 1] = media_audio_level();
        for (unsigned i = 0; i < TRACK_LEVELS; ++i) {
            unsigned h = 1 + level_history[i] * 14 / 45;
            lv_obj_set_height(bars[i], h < 15 ? h : 15);
        }
    }
    refresh();
}

static lv_obj_t *make_label(lv_obj_t *parent, int y, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_remove_style_all(label);
    lv_obj_set_width(label, WIDTH);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_black(), 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

void desktop_ui_start(void)
{
    alarm_schedule_start();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_remove_style_all(screen);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    // esp_lvgl_port converts light logical pixels to cleared SSD1309 bits.
    lv_obj_set_style_bg_color(screen, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    header = make_label(screen, 0, &lv_font_montserrat_14);
    line = make_label(screen, 16, &lv_font_montserrat_14);
    lv_obj_set_width(line, WIDTH - 4);
    lv_label_set_long_mode(line, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    sub = make_label(screen, 33, &lv_font_montserrat_14);
    footer = make_label(screen, 50, &lv_font_montserrat_14);
    large = make_label(screen, 16, &lv_font_montserrat_28);
    filename_font = lv_font_montserrat_14;
    filename_font.fallback = &music_han_font;
    for (unsigned i = 0; i < TRACK_LEVELS; ++i) {
        bars[i] = lv_obj_create(screen);
        lv_obj_remove_style_all(bars[i]);
        lv_obj_remove_flag(bars[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(bars[i], 6, 1);
        lv_obj_set_style_bg_color(bars[i], lv_color_black(), 0);
        lv_obj_set_style_bg_opa(bars[i], LV_OPA_COVER, 0);
        lv_obj_align(bars[i], LV_ALIGN_BOTTOM_LEFT, 5 + 10 * i, -15);
    }
    board_rgb_init();
    board_user_led_init();
    activity = lv_tick_get();
    refresh();
    lv_timer_create(poll, 25, NULL);
}
