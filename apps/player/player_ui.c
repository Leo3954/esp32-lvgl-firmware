#include "player_ui.h"
#include "app_theme.h"
#include "board.h"
#include "lvgl.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "media.h"
#include "music_font.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    VISIBLE_ROWS = 5, AUDIO_BARS = 15, ROW_Y = 38, ROW_PITCH = 29, TITLE_INSET_Y = 3,
    LIST_TITLE_X = 51, LIST_TITLE_WIDTH = 234,
    AUDIO_BAR_MIN = 3, AUDIO_BAR_MAX = 67, AUDIO_BAR_BOTTOM = 10, AUDIO_LEVEL_RANGE = 12,
    PHOTO_PREVIEW_W = 304, PHOTO_PREVIEW_H = 148, PHOTO_PREVIEW_Y = 36,
};
static lv_obj_t *screen;
static lv_obj_t *rows[VISIBLE_ROWS], *row_panel[VISIBLE_ROWS];
static lv_obj_t *row_badge[VISIBLE_ROWS], *row_icon[VISIBLE_ROWS], *row_arrow[VISIBLE_ROWS];
static lv_obj_t *recorder_empty, *mode_value;
static lv_obj_t *title;
static lv_obj_t *status;
static lv_obj_t *hint;
static lv_obj_t *photo_viewport;
static lv_obj_t *photo_image;
static lv_obj_t *audio_panel, *audio_time, *audio_mode, *audio_bars[AUDIO_BARS];
typedef struct {
    lv_obj_t *viewport, *main_label, *copy;
    int32_t span;
} title_scroll_t;
static title_scroll_t list_title, audio_title;
static lv_font_t title_font;
static uint8_t level_history[AUDIO_BARS];
static uint32_t audio_tick;
static unsigned last_audio_seconds = UINT32_MAX;
static lv_image_dsc_t photo_source;
static size_t selected;
static bool mode_selected;
static unsigned track_seen;
static size_t selected_photo;
static media_state_t displayed_state;
static player_page_t page;
static bool is_open;
static bool photo_requested;
static bool photo_fullscreen;
typedef enum { RECORDINGS, RECORD_ACTIONS, RECORD_DELETE_CONFIRM } recorder_view_t;
static recorder_view_t recorder_view;
static size_t recording_selection;
static unsigned recording_number, recording_action;

static const char *play_mode_label(void)
{
    static const char *const labels[] = {"List loop", "Repeat one", "Shuffle", "Play once"};
    return labels[media_play_mode()];
}

static void title_offset(void *data, int32_t offset)
{
    title_scroll_t *scroll = data;
    lv_obj_set_x(scroll->main_label, offset);
    lv_obj_set_x(scroll->copy, offset - scroll->span);
}

static void hide_title(title_scroll_t *scroll)
{
    lv_anim_delete(scroll, title_offset);
    lv_obj_add_flag(scroll->viewport, LV_OBJ_FLAG_HIDDEN);
}

static void show_title(title_scroll_t *scroll, const char *name, int32_t width)
{
    if (!lv_obj_has_flag(scroll->viewport, LV_OBJ_FLAG_HIDDEN) &&
        strcmp(lv_label_get_text(scroll->main_label), name) == 0) return;
    lv_anim_delete(scroll, title_offset);
    lv_obj_remove_flag(scroll->viewport, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(scroll->main_label, name);
    lv_point_t text_size;
    lv_text_get_size(&text_size, name, &title_font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_EXPAND);
    bool overflow = text_size.x > width;
    lv_obj_set_flag(scroll->copy, LV_OBJ_FLAG_HIDDEN, !overflow);
    lv_obj_set_x(scroll->main_label, 0);
    if (!overflow) return;

    lv_label_set_text(scroll->copy, name);
    scroll->span = text_size.x + 44;
    title_offset(scroll, 0);
    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, scroll);
    // An increasing offset moves the names right. The two copies keep the wrap continuous.
    lv_anim_set_values(&animation, 0, scroll->span);
    lv_anim_set_duration(&animation, (uint32_t)scroll->span * 28);
    lv_anim_set_delay(&animation, 750);
    lv_anim_set_exec_cb(&animation, title_offset);
    lv_anim_set_repeat_count(&animation, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&animation);
}

static void create_title_scroll(title_scroll_t *scroll, lv_obj_t *parent, int32_t width)
{
    scroll->viewport = lv_obj_create(parent);
    lv_obj_remove_style_all(scroll->viewport);
    lv_obj_remove_flag(scroll->viewport, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(scroll->viewport, width, 23);
    scroll->main_label = app_theme_label(scroll->viewport, "", false);
    scroll->copy = app_theme_label(scroll->viewport, "", false);
    lv_obj_set_width(scroll->main_label, LV_SIZE_CONTENT);
    lv_obj_set_width(scroll->copy, LV_SIZE_CONTENT);
    lv_obj_set_style_text_font(scroll->main_label, &title_font, 0);
    lv_obj_set_style_text_font(scroll->copy, &title_font, 0);
    lv_obj_add_flag(scroll->viewport, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(scroll->copy, LV_OBJ_FLAG_HIDDEN);
}

static const char *status_text(media_state_t state, size_t count)
{
    switch (state) {
    case MEDIA_SCANNING: return "Reading TF card...";
    case MEDIA_CARD_ERROR: return "Insert a FAT32 TF card, then reset";
    case MEDIA_LIST_ERROR: return "Cannot read TF folder";
    case MEDIA_READY: return page == PLAYER_RECORDER ? "Record up to 60 seconds" :
                             count ? "Select a track" : "Put MP3 or WAV in the card root";
    case MEDIA_PLAYING: return "Playing...";
    case MEDIA_UNSUPPORTED: return "Unsupported or damaged audio file";
    case MEDIA_READ_ERROR: return "File read error. Check the TF card";
    case MEDIA_AUDIO_ERROR: return "Audio output error";
    case MEDIA_OFFLINE: return "Media service unavailable";
    case MEDIA_RECORDING: return "Recording...";
    case MEDIA_SAVED: return page == PLAYER_RECORDER ? "WAV saved to TF card" : "Select a track";
    case MEDIA_MIC_ERROR: return "Microphone error";
    case MEDIA_WRITE_ERROR: return "Cannot save WAV. Check TF card";
    case MEDIA_RECORD_LIMIT: return "Recording numbering limit reached";
    case MEDIA_DELETING: return "Deleting recording...";
    case MEDIA_DELETED: return "Recording deleted";
    case MEDIA_DELETE_ERROR: return "Could not delete recording";
    case MEDIA_PHOTO_LOADING: return "Loading photo...";
    case MEDIA_PHOTO_READY:
    case MEDIA_PHOTO_TOO_LARGE:
    case MEDIA_PHOTO_ERROR:
    case MEDIA_PHOTO_MEMORY:
        return page == PLAYER_RECORDER ? "Record up to 60 seconds" :
               count ? "Select a track" : "Put MP3 or WAV in the card root";
    }
    return "";
}

static void clear_photo(void)
{
    lv_obj_add_flag(photo_image, LV_OBJ_FLAG_HIDDEN);
    if (photo_source.data) {
        lv_image_set_src(photo_image, NULL);
        lv_image_cache_drop(&photo_source);
        free((void *)photo_source.data);
        photo_source.data = NULL;
    }
}

static void layout_photo(void)
{
    bool fullscreen = photo_fullscreen && photo_source.data;
    lv_obj_t *toolbar = lv_obj_get_parent(hint);
    lv_obj_set_flag(title, LV_OBJ_FLAG_HIDDEN, fullscreen);
    lv_obj_set_flag(status, LV_OBJ_FLAG_HIDDEN, fullscreen);
    lv_obj_set_flag(toolbar, LV_OBJ_FLAG_HIDDEN, fullscreen);
    lv_obj_set_style_bg_color(screen, lv_color_hex(fullscreen ? 0x000000 : app_theme_background()), 0);
    lv_obj_set_size(photo_viewport, fullscreen ? lv_pct(100) : PHOTO_PREVIEW_W,
                    fullscreen ? lv_pct(100) : PHOTO_PREVIEW_H);
    lv_obj_align(photo_viewport, LV_ALIGN_TOP_MID, 0, fullscreen ? 0 : PHOTO_PREVIEW_Y);
    if (!photo_source.data) {
        return;
    }
    unsigned width = photo_source.header.w;
    unsigned height = photo_source.header.h;
    unsigned scale = LV_SCALE_NONE;
    if (!fullscreen) {
        unsigned x_scale = PHOTO_PREVIEW_W * LV_SCALE_NONE / width;
        unsigned y_scale = PHOTO_PREVIEW_H * LV_SCALE_NONE / height;
        unsigned fit = x_scale < y_scale ? x_scale : y_scale;
        if (fit < scale) {
            scale = fit;
        }
    }
    lv_image_set_pivot(photo_image, width / 2, height / 2);
    lv_image_set_scale(photo_image, scale);
    lv_obj_center(photo_image);
}

static void take_photo(void)
{
    media_photo_t photo;
    if (!media_take_photo(&photo)) {
        return;
    }
    if (!is_open || page != PLAYER_PHOTOS) {
        free(photo.pixels);
        return;
    }
    clear_photo();
    photo_source = (lv_image_dsc_t){
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
            .w = photo.width, .h = photo.height, .stride = photo.stride,
        },
        .data_size = photo.stride * photo.height,
        .data = photo.pixels,
    };
    lv_image_set_src(photo_image, &photo_source);
    layout_photo();
    lv_obj_remove_flag(photo_image, LV_OBJ_FLAG_HIDDEN);
}

static void request_photo(void)
{
    clear_photo();
    photo_requested = true;
    media_request_photo(selected_photo);
}

static void refresh_photos(media_state_t state)
{
    size_t count = media_photo_count();
    lv_label_set_text(title, LV_SYMBOL_IMAGE "  Photos");
    lv_label_set_text(hint, "VOL+/-: Browse   BOOT: Full screen");
    layout_photo();
    if (state == MEDIA_SCANNING || state == MEDIA_CARD_ERROR || state == MEDIA_LIST_ERROR || state == MEDIA_OFFLINE) {
        lv_label_set_text(status, status_text(state, 0));
    } else if (!count) {
        lv_label_set_text(status, "Put JPG files in the card root");
    } else if (state == MEDIA_PHOTO_LOADING) {
        lv_label_set_text(status, "Loading photo...");
    } else if (state == MEDIA_PHOTO_TOO_LARGE) {
        lv_label_set_text(status, "Photo too large. Try a smaller JPG");
    } else if (state == MEDIA_PHOTO_MEMORY) {
        lv_label_set_text(status, "Not enough memory for this photo");
    } else if (state == MEDIA_PHOTO_ERROR) {
        lv_label_set_text(status, "Use a standard non-progressive JPG");
    } else if (state == MEDIA_READ_ERROR) {
        lv_label_set_text(status, "Cannot read this photo");
    } else {
        lv_label_set_text_fmt(status, "%u/%u  %s", (unsigned)(selected_photo + 1),
                              (unsigned)count, media_photo_title(selected_photo));
    }
}

static void update_audio(bool begin)
{
    bool recording = displayed_state == MEDIA_RECORDING;
    if (page == PLAYER_MUSIC) {
        unsigned revision = media_track_revision();
        if (revision != track_seen) {
            selected = media_current_track();
            track_seen = revision;
            begin = true;
        }
    }
    uint32_t color = recording ? 0xff7b84 : 0x74dafb;
    if (begin) {
        for (unsigned i = 0; i < AUDIO_BARS; ++i) level_history[i] = 0;
        last_audio_seconds = UINT32_MAX;
        if (recording) {
            show_title(&audio_title, "Voice memo", 262);
        } else if (page == PLAYER_RECORDER) {
            char filename[16];
            snprintf(filename, sizeof(filename), "REC%04u.WAV", recording_number);
            show_title(&audio_title, filename, 262);
        } else {
            show_title(&audio_title, media_title(selected), 262);
        }
        lv_obj_set_style_border_color(audio_panel, lv_color_hex(color), 0);
    }
    for (unsigned i = 0; i + 1 < AUDIO_BARS; ++i) level_history[i] = level_history[i + 1];
    level_history[AUDIO_BARS - 1] = media_audio_level();
    unsigned low = level_history[0], high = low;
    for (unsigned i = 1; i < AUDIO_BARS; ++i) {
        unsigned level = level_history[i];
        if (level < low) low = level;
        if (level > high) high = level;
    }
    unsigned spread = high - low > AUDIO_LEVEL_RANGE ? high - low : AUDIO_LEVEL_RANGE;
    for (unsigned i = 0; i < AUDIO_BARS; ++i) {
        unsigned relative = (level_history[i] - low) * 100 / spread;
        unsigned height = AUDIO_BAR_MIN + (AUDIO_BAR_MAX - AUDIO_BAR_MIN) *
                                           (relative * 4 + level_history[i]) / 500;
        if (lv_obj_get_height(audio_bars[i]) != (int32_t)height) {
            lv_obj_set_height(audio_bars[i], height);
        }
        if (begin) lv_obj_set_style_bg_color(audio_bars[i], lv_color_hex(color), 0);
    }
    unsigned seconds = media_audio_seconds();
    if (seconds != last_audio_seconds) {
        lv_label_set_text_fmt(audio_time, "%02u:%02u", seconds / 60, seconds % 60);
        last_audio_seconds = seconds;
    }
    audio_tick = lv_tick_get();
}

static void show_volume(void)
{
    unsigned percent = media_volume();
    if (percent == 0) lv_label_set_text(status, LV_SYMBOL_MUTE "  0%  Muted");
    else lv_label_set_text_fmt(status, "%s  Volume %u%%",
                               percent >= 70 ? LV_SYMBOL_VOLUME_MAX : LV_SYMBOL_VOLUME_MID, percent);
}

static void style_list_row(unsigned index, bool visible, bool focused, const char *icon, uint32_t accent)
{
    lv_obj_t *row = row_panel[index];
    lv_obj_set_flag(row, LV_OBJ_FLAG_HIDDEN, !visible);
    if (!visible) return;
    lv_obj_set_style_bg_color(row, lv_color_hex(focused ? 0x293f59 : APP_SURFACE), 0);
    lv_obj_set_style_border_color(row, lv_color_hex(focused ? accent : APP_BORDER), 0);
    lv_obj_set_style_bg_color(row_badge[index], lv_color_hex(focused ? 0x384e68 : 0x27374e), 0);
    lv_label_set_text(row_icon[index], icon);
    lv_obj_set_style_text_color(row_icon[index], lv_color_hex(accent), 0);
    lv_obj_set_style_text_color(row_arrow[index], lv_color_hex(focused ? accent : APP_MUTED), 0);
}

static void refresh_recorder(void)
{
    size_t count = media_recording_count();
    if (recording_selection > count) recording_selection = count;
    size_t first = recording_selection / VISIBLE_ROWS * VISIBLE_ROWS;
    unsigned focused = recorder_view == RECORDINGS ? recording_selection % VISIBLE_ROWS : recording_action;
    static const char *const actions[] = {"Play", "Delete", "Back"};
    static const char *const action_icons[] = {LV_SYMBOL_PLAY, LV_SYMBOL_TRASH, LV_SYMBOL_LEFT};
    static const char *const confirm[] = {"Cancel", "Delete permanently"};
    bool empty = recorder_view == RECORDINGS && !count &&
                 (displayed_state == MEDIA_READY || displayed_state == MEDIA_DELETED);
    lv_obj_set_flag(recorder_empty, LV_OBJ_FLAG_HIDDEN, !empty);
    for (size_t i = 0; i < VISIBLE_ROWS; ++i) {
        size_t index = first + i;
        bool visible = recorder_view == RECORD_ACTIONS ? i < 3 :
                       recorder_view == RECORD_DELETE_CONFIRM ? i < 2 : index <= count;
        const char *icon = LV_SYMBOL_EDIT;
        uint32_t accent = 0xdac7ff;
        if (visible) {
            lv_obj_set_style_text_font(rows[i], app_theme_text_font(), 0);
            if (recorder_view == RECORD_ACTIONS) {
                icon = action_icons[i];
                if (i == 1) accent = 0xffadbc;
                lv_label_set_text(rows[i], actions[i]);
            } else if (recorder_view == RECORD_DELETE_CONFIRM) {
                icon = i ? LV_SYMBOL_TRASH : LV_SYMBOL_LEFT;
                if (i) accent = 0xffadbc;
                lv_label_set_text(rows[i], confirm[i]);
            } else if (index == 0) {
                icon = LV_SYMBOL_PLUS;
                accent = 0xffaebe;
                lv_label_set_text(rows[i], "New recording");
            } else {
                lv_label_set_text_fmt(rows[i], "REC%04u.WAV", media_recording_at(index - 1));
            }
        }
        style_list_row(i, visible, i == focused, icon, accent);
    }
    if (recorder_view == RECORD_ACTIONS) lv_label_set_text_fmt(status, "REC%04u.WAV", recording_number);
    else if (recorder_view == RECORD_DELETE_CONFIRM) lv_label_set_text_fmt(status, "Delete REC%04u.WAV?", recording_number);
    else if (displayed_state == MEDIA_READY && count) lv_label_set_text_fmt(status, "%u recordings", (unsigned)count);
    else lv_label_set_text(status, status_text(displayed_state, count));
    lv_label_set_text(hint, empty ? "BOOT: Record    Hold BOOT: Back" : "VOL+/-: Select    BOOT: OK");
}

static void refresh(void)
{
    media_state_t previous = displayed_state;
    displayed_state = media_state();
    bool active = displayed_state == MEDIA_PLAYING || displayed_state == MEDIA_RECORDING;
    lv_obj_add_flag(recorder_empty, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(mode_value, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_flag(audio_panel, LV_OBJ_FLAG_HIDDEN, !active || page == PLAYER_PHOTOS);
    if (!active) hide_title(&audio_title);
    if (active || page != PLAYER_MUSIC) hide_title(&list_title);
    if (page == PLAYER_PHOTOS) {
        for (unsigned i = 0; i < VISIBLE_ROWS; ++i) {
            lv_obj_add_flag(row_panel[i], LV_OBJ_FLAG_HIDDEN);
        }
        refresh_photos(displayed_state);
        return;
    }
    size_t count = media_count();
    lv_label_set_text(title, page == PLAYER_RECORDER ? LV_SYMBOL_EDIT "  Voice Recorder" :
                                                   LV_SYMBOL_AUDIO "  MP3 & WAV Player");
    if (active) {
        for (unsigned i = 0; i < VISIBLE_ROWS; ++i) lv_obj_add_flag(row_panel[i], LV_OBJ_FLAG_HIDDEN);
        update_audio(previous != displayed_state);
        if (displayed_state == MEDIA_RECORDING) {
            lv_label_set_text(audio_mode, LV_SYMBOL_EDIT "  RECORDING");
            lv_label_set_text(status, "WAV / 16 kHz");
            lv_label_set_text(hint, "BOOT: Save   Hold BOOT: Home");
        } else {
            if (page == PLAYER_MUSIC) lv_label_set_text_fmt(audio_mode, LV_SYMBOL_PLAY "  %s", play_mode_label());
            else lv_label_set_text(audio_mode, LV_SYMBOL_PLAY "  NOW PLAYING");
            show_volume();
            lv_label_set_text(hint, "VOL+/-: Volume   BOOT: Stop");
        }
        return;
    }
    if (page == PLAYER_RECORDER) {
        refresh_recorder();
        return;
    }
    size_t cursor = mode_selected ? 0 : selected + 1;
    size_t first = cursor / VISIBLE_ROWS * VISIBLE_ROWS;
    if (mode_selected || !count) hide_title(&list_title);
    for (size_t i = 0; i < VISIBLE_ROWS; ++i) {
        size_t index = first + i;
        bool focused = index == cursor && index <= count;
        style_list_row(i, index <= count, focused, index ? LV_SYMBOL_AUDIO : LV_SYMBOL_REFRESH,
                       index ? 0xffb3d0 : 0x8eeacb);
        if (index > count) continue;
        lv_obj_set_style_text_font(rows[i], index ? &title_font : app_theme_text_font(), 0);
        if (!index) {
            lv_label_set_text(rows[i], "Playback mode");
            lv_label_set_text(mode_value, play_mode_label());
            lv_obj_remove_flag(mode_value, LV_OBJ_FLAG_HIDDEN);
        } else if (focused) {
            lv_label_set_text(rows[i], "");
            lv_obj_align(list_title.viewport, LV_ALIGN_TOP_LEFT, LIST_TITLE_X, ROW_Y + TITLE_INSET_Y + ROW_PITCH * i);
            show_title(&list_title, media_title(index - 1), LIST_TITLE_WIDTH);
        } else {
            lv_label_set_text(rows[i], media_title(index - 1));
        }
    }
    if (displayed_state == MEDIA_READY && count && !mode_selected) {
        lv_label_set_text_fmt(status, "Track %u of %u   %s", (unsigned)selected + 1, (unsigned)count, play_mode_label());
    } else {
        lv_label_set_text(status, status_text(displayed_state, count));
    }
    lv_label_set_text(hint, mode_selected ? "BOOT: Change mode   VOL+/-: Select" : "VOL+/-: Select    BOOT: Play");
}

static void recorder_button(board_button_t button)
{
    bool previous = button == BOARD_BUTTON_PREVIOUS;
    bool confirm = button == BOARD_BUTTON_SELECT;
    switch (recorder_view) {
    case RECORDINGS: {
        size_t total = media_recording_count() + 1;
        if (!confirm) recording_selection = (recording_selection + (previous ? total - 1 : 1)) % total;
        else if (!recording_selection) media_record();
        else {
            recording_number = media_recording_at(recording_selection - 1);
            if (recording_number) {
                recorder_view = RECORD_ACTIONS;
                recording_action = 0;
            }
        }
        break;
    }
    case RECORD_ACTIONS:
        if (!confirm) recording_action = (recording_action + (previous ? 2 : 1)) % 3;
        else if (recording_action == 1) {
            recorder_view = RECORD_DELETE_CONFIRM;
            recording_action = 0;
        } else {
            if (recording_action == 0) media_play_recording(recording_number);
            recorder_view = RECORDINGS;
        }
        break;
    case RECORD_DELETE_CONFIRM:
        if (!confirm) recording_action ^= 1;
        else if (recording_action == 1) {
            recorder_view = RECORDINGS;
            media_delete_recording(recording_number);
        } else {
            recorder_view = RECORD_ACTIONS;
            recording_action = 1;
        }
        break;
    }
}

void player_ui_button(board_button_t button)
{
    size_t count = media_count();
    media_state_t state = media_state();
    if (state == MEDIA_PLAYING || state == MEDIA_RECORDING) {
        if (button == BOARD_BUTTON_SELECT) {
            media_stop();
        } else if (state == MEDIA_PLAYING) {
            media_change_volume(button == BOARD_BUTTON_PREVIOUS ? 10 : -10);
            show_volume();
        }
    } else if (state == MEDIA_PHOTO_LOADING || displayed_state == MEDIA_PHOTO_LOADING || state == MEDIA_DELETING) {
        return;
    } else if (page == PLAYER_PHOTOS) {
        size_t photos = media_photo_count();
        if (button == BOARD_BUTTON_SELECT && photo_source.data) {
            photo_fullscreen = !photo_fullscreen;
            layout_photo();
        } else if (photos && button != BOARD_BUTTON_SELECT) {
            if (button == BOARD_BUTTON_PREVIOUS) {
                selected_photo = selected_photo ? selected_photo - 1 : photos - 1;
            } else {
                selected_photo = (selected_photo + 1) % photos;
            }
            request_photo();
            refresh();
        }
    } else if (page == PLAYER_RECORDER) {
        recorder_button(button);
        refresh();
    } else if (count) {
        if (button != BOARD_BUTTON_SELECT) {
            size_t cursor = mode_selected ? 0 : selected + 1;
            cursor = (cursor + (button == BOARD_BUTTON_PREVIOUS ? count : 1)) % (count + 1);
            mode_selected = cursor == 0;
            if (cursor) selected = cursor - 1;
        } else if (mode_selected) {
            media_cycle_play_mode();
        } else {
            track_seen = media_track_revision();
            media_play(selected);
        }
        refresh();
    }
}

static void poll_player(lv_timer_t *timer)
{
    (void)timer;
    take_photo();
    if (!is_open) {
        return;
    }
    if (page == PLAYER_PHOTOS && !photo_requested && media_photo_count() && media_state() != MEDIA_SCANNING) {
        request_photo();
    }
    if (displayed_state != media_state()) {
        refresh();
    } else if ((displayed_state == MEDIA_PLAYING || displayed_state == MEDIA_RECORDING) &&
               lv_tick_elaps(audio_tick) >= 90) {
        update_audio(false);
    }
}

static void create_audio_panel(void)
{
    audio_panel = lv_obj_create(screen);
    lv_obj_remove_style_all(audio_panel);
    lv_obj_remove_flag(audio_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(audio_panel, 290, 145);
    lv_obj_align(audio_panel, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_set_style_radius(audio_panel, 13, 0);
    lv_obj_set_style_bg_color(audio_panel, lv_color_hex(APP_SURFACE), 0);
    lv_obj_set_style_bg_opa(audio_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(audio_panel, 1, 0);
    audio_mode = app_theme_label(audio_panel, "", true);
    lv_obj_align(audio_mode, LV_ALIGN_TOP_LEFT, 13, 12);
    create_title_scroll(&audio_title, audio_panel, 262);
    lv_obj_align(audio_title.viewport, LV_ALIGN_TOP_LEFT, 13, 38);
    audio_time = app_theme_label(audio_panel, "00:00", false);
    lv_obj_set_style_text_font(audio_time, app_theme_large_font(), 0);
    lv_obj_align(audio_time, LV_ALIGN_TOP_RIGHT, -13, 6);
    for (unsigned i = 0; i < AUDIO_BARS; ++i) {
        audio_bars[i] = lv_obj_create(audio_panel);
        lv_obj_remove_style_all(audio_bars[i]);
        lv_obj_set_size(audio_bars[i], 10, AUDIO_BAR_MIN);
        lv_obj_set_style_radius(audio_bars[i], 4, 0);
        lv_obj_set_style_bg_opa(audio_bars[i], 136 + i * 8, 0);
        lv_obj_align(audio_bars[i], LV_ALIGN_BOTTOM_LEFT, 15 + i * 18, -AUDIO_BAR_BOTTOM);
    }
    lv_obj_add_flag(audio_panel, LV_OBJ_FLAG_HIDDEN);
}

void player_ui_start(void)
{
    title_font = lv_font_montserrat_18;
    title_font.fallback = &music_han_font;
    screen = lv_obj_create(NULL);
    app_theme_screen(screen);

    // Create the clipped viewport below the title, filename and controls in draw order.
    photo_viewport = lv_obj_create(screen);
    lv_obj_remove_style_all(photo_viewport);
    lv_obj_remove_flag(photo_viewport, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    photo_image = lv_image_create(photo_viewport);
    lv_obj_add_flag(photo_image, LV_OBJ_FLAG_HIDDEN);

    title = app_theme_label(screen, "", false);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);

    for (unsigned i = 0; i < VISIBLE_ROWS; ++i) {
        row_panel[i] = lv_obj_create(screen);
        lv_obj_remove_style_all(row_panel[i]);
        lv_obj_remove_flag(row_panel[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(row_panel[i], 292, 26);
        lv_obj_set_style_bg_opa(row_panel[i], LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row_panel[i], 1, 0);
        lv_obj_set_style_radius(row_panel[i], 7, 0);
        lv_obj_align(row_panel[i], LV_ALIGN_TOP_LEFT, 14, ROW_Y + ROW_PITCH * i);

        row_badge[i] = lv_obj_create(row_panel[i]);
        lv_obj_remove_style_all(row_badge[i]);
        lv_obj_remove_flag(row_badge[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(row_badge[i], 23, 19);
        lv_obj_set_style_bg_opa(row_badge[i], LV_OPA_COVER, 0);
        lv_obj_set_style_radius(row_badge[i], 5, 0);
        lv_obj_align(row_badge[i], LV_ALIGN_LEFT_MID, 5, 0);
        row_icon[i] = app_theme_label(row_badge[i], "", false);
        lv_obj_set_style_text_font(row_icon[i], LV_FONT_DEFAULT, 0);
        lv_obj_center(row_icon[i]);
        rows[i] = app_theme_label(row_panel[i], "", false);
        lv_label_set_long_mode(rows[i], LV_LABEL_LONG_MODE_CLIP);
        lv_obj_set_style_text_align(rows[i], LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_width(rows[i], LIST_TITLE_WIDTH - 5);
        lv_obj_align(rows[i], LV_ALIGN_LEFT_MID, 36, 0);
        row_arrow[i] = app_theme_label(row_panel[i], LV_SYMBOL_RIGHT, true);
        lv_obj_set_style_text_font(row_arrow[i], LV_FONT_DEFAULT, 0);
        lv_obj_align(row_arrow[i], LV_ALIGN_RIGHT_MID, -6, 0);
    }
    mode_value = app_theme_label(row_panel[0], "", true);
    lv_obj_set_style_text_font(mode_value, LV_FONT_DEFAULT, 0);
    lv_obj_set_style_text_color(mode_value, lv_color_hex(0x8eeacb), 0);
    lv_obj_align(mode_value, LV_ALIGN_RIGHT_MID, -25, 0);
    create_title_scroll(&list_title, screen, LIST_TITLE_WIDTH);

    recorder_empty = lv_obj_create(screen);
    lv_obj_remove_style_all(recorder_empty);
    lv_obj_remove_flag(recorder_empty, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(recorder_empty, 292, 98);
    lv_obj_set_style_bg_color(recorder_empty, lv_color_hex(APP_SURFACE), 0);
    lv_obj_set_style_bg_opa(recorder_empty, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(recorder_empty, lv_color_hex(APP_BORDER), 0);
    lv_obj_set_style_border_width(recorder_empty, 1, 0);
    lv_obj_set_style_radius(recorder_empty, 10, 0);
    lv_obj_align(recorder_empty, LV_ALIGN_TOP_MID, 0, 76);
    lv_obj_t *empty_icon = app_theme_label(recorder_empty, LV_SYMBOL_EDIT, false);
    lv_obj_set_style_text_font(empty_icon, app_theme_large_font(), 0);
    lv_obj_set_style_text_color(empty_icon, lv_color_hex(0xdac7ff), 0);
    lv_obj_align(empty_icon, LV_ALIGN_TOP_MID, 0, 7);
    lv_obj_t *empty_title = app_theme_label(recorder_empty, "No recordings yet", false);
    lv_obj_align(empty_title, LV_ALIGN_TOP_MID, 0, 44);
    lv_obj_t *empty_hint = app_theme_label(recorder_empty, "Start a new voice memo", true);
    lv_obj_set_style_text_font(empty_hint, LV_FONT_DEFAULT, 0);
    lv_obj_align(empty_hint, LV_ALIGN_TOP_MID, 0, 67);
    lv_obj_add_flag(recorder_empty, LV_OBJ_FLAG_HIDDEN);

    status = app_theme_label(screen, "", false);
    lv_label_set_long_mode(status, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_size(status, 292, 20);
    lv_obj_align(status, LV_ALIGN_BOTTOM_LEFT, 14, -34);
    create_audio_panel();
    hint = app_theme_toolbar(screen, "");
    lv_timer_create(poll_player, 10, NULL);
}

void player_ui_open(player_page_t target)
{
    page = target;
    if (page == PLAYER_RECORDER) {
        recorder_view = RECORDINGS;
        recording_selection = 0;
    } else if (page == PLAYER_MUSIC) {
        music_font_prepare();
        if (selected >= media_count()) selected = 0;
        mode_selected = false;
    }
    photo_requested = false;
    photo_fullscreen = false;
    is_open = true;
    layout_photo();
    refresh();
    lv_screen_load(screen);
}

bool player_ui_close(void)
{
    media_state_t state = media_state();
    if (state == MEDIA_PLAYING || state == MEDIA_RECORDING) {
        media_stop();
        return false;
    }
    if (state == MEDIA_PHOTO_LOADING || state == MEDIA_DELETING) {
        return false;
    }
    is_open = false;
    hide_title(&list_title);
    hide_title(&audio_title);
    if (page == PLAYER_MUSIC) music_font_release();
    clear_photo();
    return true;
}
