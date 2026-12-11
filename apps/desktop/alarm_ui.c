#include "alarm_ui.h"
#include "alarm_schedule.h"
#include "app_theme.h"
#include "system_settings.h"
#include <stdio.h>
#include <string.h>

typedef enum { LIST, FORM, EDIT_HOUR, EDIT_MINUTE, REPEAT, DELETE_CONFIRM } alarm_view_t;
enum { ROWS = 8, VISIBLE_ALARMS = 3 };
enum { FORM_HOUR, FORM_MINUTE, FORM_REPEAT, FORM_ENABLED, FORM_SAVE, FORM_DELETE };
static const char *const weekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

static lv_obj_t *screen, *title, *summary, *rows[ROWS], *editor_time, *editor_field, *hint;
static lv_obj_t *list_panel, *add_card, *add_label, *empty_label;
static struct {
    lv_obj_t *panel, *time, *repeat, *track, *thumb, *state;
} cards[VISIBLE_ALARMS];
static lv_obj_t *ring_panel, *ring_heading, *ring_time;
static alarm_view_t view;
static alarm_config_t draft;
static unsigned slot, cursor, form_cursor, list_focus;
static bool adding, save_failed;
static uint8_t shown_alarms;

static const char *repeat_text(unsigned days, char *text, size_t size)
{
    if (!days) return "Once";
    if (days == 0x7f) return "Every day";
    if (days == 0x3e) return "Weekdays";
    if (days == 0x41) return "Weekend";
    size_t used = 0;
    text[0] = '\0';
    for (unsigned i = 0; i < 7; ++i) {
        if (!(days & (1U << ((i + 1) % 7)))) continue;
        int added = snprintf(text + used, size - used, "%s%s", used ? " " : "", weekdays[i]);
        if (added < 0 || (size_t)added >= size - used) break;
        used += added;
    }
    return text;
}

static unsigned used_count(void)
{
    unsigned count = 0;
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) count += alarm_schedule_get(i)->used;
    return count;
}

static unsigned slot_at(unsigned index)
{
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
        if (!alarm_schedule_get(i)->used) continue;
        if (index == 0) return i;
        --index;
    }
    return ALARM_SLOTS;
}

static unsigned first_free_slot(void)
{
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
        if (!alarm_schedule_get(i)->used) return i;
    }
    return ALARM_SLOTS;
}

static unsigned advance(unsigned value, unsigned count, board_button_t button)
{
    return (value + (button == BOARD_BUTTON_PREVIOUS ? count - 1 : 1)) % count;
}

static unsigned focused_alarm(void)
{
    return list_focus ? (list_focus - 1) / 2 : 0;
}

static bool switch_focused(void)
{
    return list_focus && list_focus % 2 == 0;
}

static void refresh_list(unsigned count)
{
    unsigned first = focused_alarm() / VISIBLE_ALARMS * VISIBLE_ALARMS;
    lv_label_set_text_fmt(summary, "%u/%u", count, ALARM_SLOTS);
    lv_obj_set_style_bg_color(add_card, lv_color_hex(list_focus ? APP_SURFACE : APP_FOCUS), 0);
    lv_label_set_text(add_label, count < ALARM_SLOTS ? LV_SYMBOL_PLUS "  Add alarm" : "Alarm list full");
    lv_obj_set_flag(empty_label, LV_OBJ_FLAG_HIDDEN, count != 0);

    for (unsigned i = 0; i < VISIBLE_ALARMS; ++i) {
        unsigned index = first + i;
        lv_obj_set_flag(cards[i].panel, LV_OBJ_FLAG_HIDDEN, index >= count);
        if (index >= count) continue;

        const alarm_config_t *alarm = alarm_schedule_get(slot_at(index));
        bool selected = list_focus && focused_alarm() == index;
        bool select_switch = selected && switch_focused();
        char repeat[32];
        lv_label_set_text_fmt(cards[i].time, "%02u:%02u", alarm->hour, alarm->minute);
        lv_label_set_text(cards[i].repeat, repeat_text(alarm->days, repeat, sizeof(repeat)));
        lv_obj_set_style_bg_color(cards[i].panel, lv_color_hex(selected && !select_switch ? APP_FOCUS : APP_SURFACE), 0);
        lv_obj_set_style_bg_color(cards[i].track, lv_color_hex(alarm->enabled ? 0x16765f : 0x405371), 0);
        lv_obj_set_style_outline_width(cards[i].track, select_switch ? 2 : 0, 0);
        lv_obj_align(cards[i].thumb, alarm->enabled ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID,
                     alarm->enabled ? -4 : 4, 0);
        lv_label_set_text(cards[i].state, alarm->enabled ? "ON" : "OFF");
        lv_obj_align(cards[i].state, alarm->enabled ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID,
                     alarm->enabled ? 7 : -5, 0);
    }
    if (!save_failed) {
        const char *action = !list_focus ? (count < ALARM_SLOTS ? "Add" : NULL) :
                             switch_focused() ? "On/Off" : "Edit";
        if (action) lv_label_set_text_fmt(hint, "VOL Select   BOOT %s   Hold Home", action);
        else lv_label_set_text(hint, "VOL Select   Hold BOOT Home");
    }
}

static void show_rows(unsigned visible, unsigned selected)
{
    for (unsigned i = 0; i < ROWS; ++i) {
        lv_obj_set_flag(rows[i], LV_OBJ_FLAG_HIDDEN, i >= visible);
        if (i < visible) {
            lv_obj_set_style_bg_color(rows[i], lv_color_hex(i == selected ? APP_FOCUS : APP_SURFACE), 0);
        }
    }
    lv_obj_set_flag(editor_time, LV_OBJ_FLAG_HIDDEN, visible != 0);
    lv_obj_set_flag(editor_field, LV_OBJ_FLAG_HIDDEN, visible != 0);
}

static void refresh(void)
{
    unsigned count = used_count();
    unsigned form_count = adding ? 5 : 6;
    app_theme_localize(title, "Alarm", "闹钟");
    lv_label_set_text(summary, "");
    lv_label_set_text(hint, save_failed ? "Save failed   BOOT: Retry" : "VOL+/-: Select    BOOT: Open");
    lv_obj_set_flag(list_panel, LV_OBJ_FLAG_HIDDEN, view != LIST);
    char repeat[32];

    switch (view) {
    case LIST:
        for (unsigned i = 0; i < ROWS; ++i) {
            lv_obj_add_flag(rows[i], LV_OBJ_FLAG_HIDDEN);
        }
        lv_obj_add_flag(editor_time, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(editor_field, LV_OBJ_FLAG_HIDDEN);
        refresh_list(count);
        break;

    case FORM:
        lv_label_set_text(summary, adding ? "New" : "Edit");
        show_rows(form_count, form_cursor);
        lv_label_set_text_fmt(rows[0], "Hour                    %02u", draft.hour);
        lv_label_set_text_fmt(rows[1], "Minute                %02u", draft.minute);
        lv_label_set_text_fmt(rows[2], "Repeat                 %s", repeat_text(draft.days, repeat, sizeof(repeat)));
        lv_label_set_text_fmt(rows[3], "Switch                 %s", draft.enabled ? "ON" : "OFF");
        lv_label_set_text(rows[4], LV_SYMBOL_OK "  Save alarm");
        if (!adding) lv_label_set_text(rows[5], LV_SYMBOL_TRASH "  Delete alarm");
        break;

    case EDIT_HOUR:
    case EDIT_MINUTE:
        show_rows(0, 0);
        lv_label_set_text_fmt(editor_time, "%02u:%02u", draft.hour, draft.minute);
        lv_label_set_text(editor_field, view == EDIT_HOUR ? "Set hour" : "Set minute");
        lv_label_set_text(hint, "VOL+/-: Adjust    BOOT: Done");
        break;

    case REPEAT:
        lv_label_set_text(summary, draft.days ? "Repeat" : "Once");
        show_rows(8, cursor);
        for (unsigned i = 0; i < 7; ++i) {
            bool checked = draft.days & (1U << ((i + 1) % 7));
            lv_label_set_text_fmt(rows[i], "%s  %s", checked ? LV_SYMBOL_OK : "-", weekdays[i]);
        }
        lv_label_set_text(rows[7], "Done");
        lv_label_set_text(hint, "VOL+/-: Select    BOOT: Toggle / Done");
        break;

    case DELETE_CONFIRM:
        lv_label_set_text_fmt(summary, "%02u:%02u", draft.hour, draft.minute);
        show_rows(2, cursor);
        lv_label_set_text(rows[0], "Cancel");
        lv_label_set_text(rows[1], LV_SYMBOL_TRASH "  Delete this alarm");
        break;
    }
}

static void enter_form(void)
{
    adding = list_focus == 0;
    slot = adding ? first_free_slot() : slot_at(focused_alarm());
    if (slot == ALARM_SLOTS) return;
    if (adding) {
        draft = (alarm_config_t){ .hour = 7, .enabled = 1, .used = 1 };
        time_t next = time(NULL) + 60;
        struct tm local;
        if (system_clock_valid(next) && localtime_r(&next, &local)) {
            draft.hour = local.tm_hour;
            draft.minute = local.tm_min;
        }
    } else {
        draft = *alarm_schedule_get(slot);
    }
    form_cursor = FORM_HOUR;
    view = FORM;
}

void alarm_ui_button(board_button_t button)
{
    bool confirm = button == BOARD_BUTTON_SELECT;
    save_failed = false;
    switch (view) {
    case LIST:
        if (!confirm) {
            list_focus = advance(list_focus, 2 * used_count() + 1, button);
        } else if (switch_focused()) {
            unsigned selected_slot = slot_at(focused_alarm());
            if (selected_slot < ALARM_SLOTS) {
                alarm_config_t alarm = *alarm_schedule_get(selected_slot);
                alarm.enabled = !alarm.enabled;
                save_failed = !alarm_schedule_save(selected_slot, alarm);
            }
        } else {
            enter_form();
        }
        break;
    case FORM:
        if (!confirm) form_cursor = advance(form_cursor, adding ? 5 : 6, button);
        else if (form_cursor == FORM_HOUR || form_cursor == FORM_MINUTE) {
            view = form_cursor == FORM_HOUR ? EDIT_HOUR : EDIT_MINUTE;
        } else if (form_cursor == FORM_REPEAT) {
            cursor = 0;
            view = REPEAT;
        } else if (form_cursor == FORM_ENABLED) {
            draft.enabled ^= 1;
        } else if (form_cursor == FORM_SAVE) {
            if (alarm_schedule_save(slot, draft)) {
                if (adding) {
                    unsigned index = 0;
                    for (unsigned i = 0; i < slot; ++i) {
                        index += alarm_schedule_get(i)->used;
                    }
                    list_focus = 2 * index + 1;
                }
                view = LIST;
            } else save_failed = true;
        } else {
            cursor = 0;
            view = DELETE_CONFIRM;
        }
        break;
    case EDIT_HOUR:
    case EDIT_MINUTE:
        if (confirm) view = FORM;
        else if (view == EDIT_HOUR) draft.hour = advance(draft.hour, 24, button);
        else draft.minute = advance(draft.minute, 60, button);
        break;
    case REPEAT:
        if (!confirm) cursor = advance(cursor, 8, button);
        else if (cursor == 7) view = FORM;
        else draft.days ^= 1U << ((cursor + 1) % 7);
        break;
    case DELETE_CONFIRM:
        if (!confirm) cursor ^= 1;
        else if (!cursor) view = FORM;
        else if (alarm_schedule_save(slot, (alarm_config_t){0})) {
            list_focus = 0;
            view = LIST;
        } else save_failed = true;
        break;
    }
    refresh();
}

bool alarm_ui_close(void)
{
    if (view == LIST) return true;
    if (view == FORM) {
        view = LIST;
    } else {
        view = FORM;
    }
    save_failed = false;
    refresh();
    return false;
}

static lv_obj_t *create_panel(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, width, height);
    lv_obj_set_style_radius(panel, radius, 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(color), 0);
    return panel;
}

static void create_list(void)
{
    list_panel = create_panel(screen, 288, 168, 0, 0);
    lv_obj_set_style_bg_opa(list_panel, LV_OPA_TRANSP, 0);
    lv_obj_align(list_panel, LV_ALIGN_TOP_MID, 0, 35);
    add_card = create_panel(list_panel, 288, 27, 8, APP_SURFACE);
    add_label = app_theme_label(add_card, "", false);
    lv_obj_align(add_label, LV_ALIGN_LEFT_MID, 12, 0);
    empty_label = app_theme_label(list_panel, "No alarms set", true);
    lv_obj_align(empty_label, LV_ALIGN_CENTER, 0, 10);

    for (unsigned i = 0; i < VISIBLE_ALARMS; ++i) {
        cards[i].panel = create_panel(list_panel, 288, 40, 10, APP_SURFACE);
        lv_obj_align(cards[i].panel, LV_ALIGN_TOP_MID, 0, 33 + 45 * i);
        cards[i].time = app_theme_label(cards[i].panel, "", false);
        lv_obj_set_style_text_font(cards[i].time, app_theme_large_font(), 0);
        lv_obj_align(cards[i].time, LV_ALIGN_LEFT_MID, 12, 0);
        cards[i].repeat = app_theme_label(cards[i].panel, "", true);
        lv_obj_set_size(cards[i].repeat, 113, LV_SIZE_CONTENT);
        lv_obj_set_style_text_font(cards[i].repeat, &lv_font_montserrat_14, 0);
        lv_label_set_long_mode(cards[i].repeat, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(cards[i].repeat, LV_ALIGN_LEFT_MID, 97, 0);

        cards[i].track = create_panel(cards[i].panel, 60, 24, LV_RADIUS_CIRCLE, 0x405371);
        lv_obj_set_style_outline_color(cards[i].track, lv_color_hex(0x9cecff), 0);
        lv_obj_set_style_outline_pad(cards[i].track, 2, 0);
        lv_obj_align(cards[i].track, LV_ALIGN_RIGHT_MID, -10, 0);
        cards[i].thumb = create_panel(cards[i].track, 16, 16, LV_RADIUS_CIRCLE, 0xffffff);
        cards[i].state = app_theme_label(cards[i].track, "", false);
        lv_obj_set_style_text_font(cards[i].state, &lv_font_montserrat_14, 0);
    }
}

static void create_screen(void)
{
    screen = lv_obj_create(NULL);
    title = app_theme_label(screen, "", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 16, 11);
    summary = app_theme_label(screen, "", true);
    lv_obj_align(summary, LV_ALIGN_TOP_RIGHT, -16, 11);
    create_list();
    for (unsigned i = 0; i < ROWS; ++i) {
        rows[i] = app_theme_label(screen, "", false);
        lv_obj_set_size(rows[i], 288, 19);
        lv_obj_set_style_pad_left(rows[i], 8, 0);
        lv_obj_set_style_radius(rows[i], 4, 0);
        lv_obj_set_style_bg_opa(rows[i], LV_OPA_COVER, 0);
        lv_label_set_long_mode(rows[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_align(rows[i], LV_ALIGN_TOP_MID, 0, 36 + 21 * i);
    }
    editor_time = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(editor_time, &lv_font_montserrat_48, 0);
    lv_obj_align(editor_time, LV_ALIGN_CENTER, 0, -16);
    editor_field = app_theme_label(screen, "", true);
    lv_obj_align(editor_field, LV_ALIGN_CENTER, 0, 30);
    hint = app_theme_toolbar(screen, "");
}

void alarm_ui_open(void)
{
    if (!screen) create_screen();
    view = LIST;
    list_focus = 0;
    save_failed = false;
    app_theme_screen(screen);
    refresh();
    lv_screen_load(screen);
}

static void create_ring_panel(void)
{
    ring_panel = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(ring_panel);
    lv_obj_remove_flag(ring_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(ring_panel, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(ring_panel, lv_color_hex(0x101624), 0);
    lv_obj_set_style_bg_grad_color(ring_panel, lv_color_hex(0x2e4676), 0);
    lv_obj_set_style_bg_grad_dir(ring_panel, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(ring_panel, LV_OPA_COVER, 0);
    lv_obj_t *bell = app_theme_label(ring_panel, LV_SYMBOL_BELL, false);
    lv_obj_set_style_text_font(bell, app_theme_large_font(), 0);
    lv_obj_set_style_text_color(bell, lv_color_hex(0xffce8e), 0);
    lv_obj_align(bell, LV_ALIGN_TOP_MID, 0, 18);
    ring_heading = app_theme_label(ring_panel, "", false);
    lv_obj_align(ring_heading, LV_ALIGN_TOP_MID, 0, 55);
    ring_time = app_theme_label(ring_panel, "", false);
    lv_obj_set_style_text_font(ring_time, &lv_font_montserrat_48, 0);
    lv_obj_align(ring_time, LV_ALIGN_TOP_MID, 0, 84);

    lv_obj_t *snooze = app_theme_label(ring_panel, "VOL+: Snooze 5 min", false);
    lv_obj_t *stop = app_theme_label(ring_panel, "BOOT: Stop", false);
    lv_obj_align(snooze, LV_ALIGN_BOTTOM_MID, 0, -55);
    lv_obj_align(stop, LV_ALIGN_BOTTOM_MID, 0, -27);
}

void alarm_ui_update_ring(uint8_t alarms)
{
    if (!alarms) {
        if (ring_panel && shown_alarms) {
            lv_obj_add_flag(ring_panel, LV_OBJ_FLAG_HIDDEN);
            if (lv_screen_active() == screen && view == LIST) refresh();
        }
        shown_alarms = 0;
        return;
    }
    if (!ring_panel) create_ring_panel();
    if (!shown_alarms) lv_obj_remove_flag(ring_panel, LV_OBJ_FLAG_HIDDEN);
    if (alarms != shown_alarms) {
        app_theme_localize(ring_heading, "Alarm", "闹钟");
        shown_alarms = alarms;
    }
    struct tm local;
    time_t now = time(NULL);
    char output[6] = "--:--";
    if (system_clock_valid(now) && localtime_r(&now, &local)) strftime(output, sizeof(output), "%H:%M", &local);
    if (strcmp(lv_label_get_text(ring_time), output) != 0) lv_label_set_text(ring_time, output);
}
