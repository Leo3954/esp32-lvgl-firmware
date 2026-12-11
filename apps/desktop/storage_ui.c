#include "storage_ui.h"
#include "app_theme.h"
#include "media.h"

static const struct {
    const char *name, *chinese, *subtitle, *symbol;
    uint32_t accent, icon_bg;
    player_page_t destination;
} sections[] = {
    {"Music", "音乐", "MP3 / WAV", LV_SYMBOL_AUDIO, 0xffb3d0, 0x823751, PLAYER_MUSIC},
    {"Photos", "相册", "JPG / JPEG", LV_SYMBOL_IMAGE, 0x8cefe4, 0x23686b, PLAYER_PHOTOS},
    {"Recordings", "录音", "Voice memos / WAV", LV_SYMBOL_EDIT, 0xdac7ff, 0x574583, PLAYER_RECORDER},
};
enum { SECTION_COUNT = sizeof(sections) / sizeof(sections[0]) };

static lv_obj_t *screen, *title, *card_status, *status_label, *hint;
static struct {
    lv_obj_t *panel, *name, *count, *arrow;
} rows[SECTION_COUNT];
static unsigned selected;
static media_state_t displayed_state;

static bool storage_available(media_state_t state)
{
    return state != MEDIA_SCANNING && state != MEDIA_CARD_ERROR &&
           state != MEDIA_LIST_ERROR && state != MEDIA_OFFLINE;
}

static lv_obj_t *create_panel(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_remove_style_all(panel);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, width, height);
    lv_obj_set_style_radius(panel, radius, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    return panel;
}

static void refresh(void)
{
    media_state_t state = media_state();
    displayed_state = state;
    bool ready = storage_available(state);
    bool reading = state == MEDIA_SCANNING;
    lv_obj_set_style_bg_color(card_status, lv_color_hex(ready ? 0x204a40 : reading ? 0x22435d : 0x543837), 0);
    lv_obj_set_style_text_color(status_label, lv_color_hex(ready ? 0x9cf4c8 : reading ? 0xc0e6ff : 0xffc6ad), 0);
    lv_label_set_text(status_label, ready ? LV_SYMBOL_OK "  Ready" : reading ? "Reading..." : "Check TF");

    const size_t counts[SECTION_COUNT] = {media_count(), media_photo_count(), media_recording_count()};
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        bool focused = ready && i == selected;
        uint32_t accent = sections[i].accent;
        lv_obj_set_style_bg_color(rows[i].panel, lv_color_hex(focused ? 0x263b52 : APP_SURFACE), 0);
        lv_obj_set_style_border_color(rows[i].panel, lv_color_hex(focused ? accent : APP_BORDER), 0);
        lv_obj_set_style_text_color(rows[i].count, lv_color_hex(ready ? accent : APP_MUTED), 0);
        lv_obj_set_style_text_color(rows[i].arrow, lv_color_hex(focused ? accent : APP_MUTED), 0);
        lv_obj_set_flag(rows[i].arrow, LV_OBJ_FLAG_HIDDEN, !ready);
        if (ready) lv_label_set_text_fmt(rows[i].count, "%u", (unsigned)counts[i]);
        else lv_label_set_text(rows[i].count, "--");
    }
    lv_label_set_text(hint, ready ? "VOL+/-: Select   BOOT: Open" :
                      reading ? "Scanning TF card..." : "Insert FAT32 TF card and restart");
}

bool storage_ui_button(board_button_t button, player_page_t *destination)
{
    if (!storage_available(media_state())) return false;
    if (button == BOARD_BUTTON_SELECT) {
        *destination = sections[selected].destination;
        return true;
    }
    unsigned step = button == BOARD_BUTTON_PREVIOUS ? SECTION_COUNT - 1 : 1;
    selected = (selected + step) % SECTION_COUNT;
    refresh();
    return false;
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (lv_screen_active() == screen && media_state() != displayed_state) refresh();
}

static void create_screen(void)
{
    screen = lv_obj_create(NULL);
    title = app_theme_label(screen, "", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 13);
    card_status = create_panel(screen, 94, 24, 12, APP_SURFACE);
    lv_obj_align(card_status, LV_ALIGN_TOP_RIGHT, -14, 9);
    status_label = app_theme_label(card_status, "", false);
    lv_obj_set_style_text_font(status_label, LV_FONT_DEFAULT, 0);
    lv_obj_center(status_label);

    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        lv_obj_t *panel = create_panel(screen, 292, 46, 10, APP_SURFACE);
        rows[i].panel = panel;
        lv_obj_set_style_border_width(panel, 1, 0);
        lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 40 + 51 * i);
        lv_obj_t *icon = create_panel(panel, 33, 32, 8, sections[i].icon_bg);
        lv_obj_align(icon, LV_ALIGN_LEFT_MID, 9, 0);
        lv_obj_t *glyph = app_theme_label(icon, sections[i].symbol, false);
        lv_obj_set_style_text_font(glyph, &lv_font_montserrat_18, 0);
        lv_obj_set_style_text_color(glyph, lv_color_hex(sections[i].accent), 0);
        lv_obj_center(glyph);

        rows[i].name = app_theme_label(panel, "", false);
        lv_obj_align(rows[i].name, LV_ALIGN_TOP_LEFT, 53, 5);
        lv_obj_t *format = app_theme_label(panel, sections[i].subtitle, true);
        lv_obj_set_style_text_font(format, LV_FONT_DEFAULT, 0);
        lv_obj_align(format, LV_ALIGN_TOP_LEFT, 53, 24);

        rows[i].count = app_theme_label(panel, "", false);
        lv_obj_set_style_text_font(rows[i].count, app_theme_large_font(), 0);
        lv_obj_align(rows[i].count, LV_ALIGN_RIGHT_MID, -39, 0);
        rows[i].arrow = app_theme_label(panel, LV_SYMBOL_RIGHT, true);
        lv_obj_set_style_text_font(rows[i].arrow, LV_FONT_DEFAULT, 0);
        lv_obj_align(rows[i].arrow, LV_ALIGN_RIGHT_MID, -12, 0);
    }
    hint = app_theme_toolbar(screen, "");
    lv_timer_create(tick, 200, NULL);
}

void storage_ui_open(void)
{
    if (!screen) create_screen();
    app_theme_screen(screen);
    app_theme_localize(title, LV_SYMBOL_SD_CARD "  TF Card", "存储");
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        app_theme_localize(rows[i].name, sections[i].name, sections[i].chinese);
    }
    refresh();
    lv_screen_load(screen);
}
