#include "lights_ui.h"
#include "app_theme.h"
#include "board_rgb.h"
#include "lvgl.h"

typedef struct {
    const char *name;
    uint32_t color;
    uint8_t red, green, blue;
} light_preset_t;

static const light_preset_t presets[] = {
    { "Off",     0x687887,  0,  0,  0 },
    { "Red",     0xf2757a, 48,  0,  0 },
    { "Green",   0x72d7a1,  0, 48,  0 },
    { "Blue",    0x83abff,  0,  0, 48 },
    { "White",   0xe8f4ff, 32, 32, 32 },
    { "Breathe", 0x6cded5,  0, 36, 32 },
};
enum {
    PRESET_COUNT = sizeof(presets) / sizeof(presets[0]),
    BREATHE = PRESET_COUNT - 1,
    BREATHE_MS = 2400,
};

static lv_obj_t *screen;
static lv_obj_t *rows[PRESET_COUNT];
static lv_obj_t *status;
static lv_obj_t *preview;
static lv_timer_t *animation;
static unsigned selected, active;
static uint32_t breathe_start;
static bool led_available;
static bool led_error;

static void refresh(void)
{
    for (unsigned i = 0; i < PRESET_COUNT; ++i) {
        lv_obj_set_style_bg_color(rows[i], lv_color_hex(i == selected ? 0x25506e : 0x172537), 0);
        lv_obj_set_style_border_color(rows[i], lv_color_hex(i == selected ? 0x6dcdf4 : 0x293d54), 0);
    }
    if (!led_available || led_error) {
        lv_label_set_text(status, "RGB output unavailable");
    } else {
        lv_label_set_text_fmt(status, "On board: %s", presets[active].name);
    }
    lv_obj_set_style_bg_color(preview, lv_color_hex(presets[active].color), 0);
    lv_obj_set_style_bg_opa(preview, !led_available || led_error || !active ? LV_OPA_30 : LV_OPA_COVER, 0);
}

static esp_err_t set_level(unsigned preset, unsigned level)
{
    const light_preset_t *p = &presets[preset];
    return board_rgb_set(p->red * level / 255, p->green * level / 255, p->blue * level / 255);
}

static void animate(lv_timer_t *timer)
{
    uint32_t phase = lv_tick_elaps(breathe_start) % BREATHE_MS;
    uint32_t half = BREATHE_MS / 2;
    uint32_t ramp = phase < half ? phase : BREATHE_MS - phase;
    if (set_level(BREATHE, ramp * 255 / half) != ESP_OK) {
        lv_timer_pause(timer);
        led_error = true;
        refresh();
    } else if (lv_screen_active() == screen) {
        lv_obj_set_style_bg_opa(preview, 40 + ramp * 215 / half, 0);
    }
}

static void apply_preset(unsigned preset)
{
    if (!led_available) return;
    unsigned previous = active;
    lv_timer_pause(animation);
    led_error = set_level(preset, preset == BREATHE ? 0 : 255) != ESP_OK;
    if (!led_error) {
        active = preset;
        if (active == BREATHE) breathe_start = lv_tick_get();
    }
    if (active == BREATHE && (!led_error || previous == BREATHE)) lv_timer_resume(animation);
}

void lights_ui_button(board_button_t button)
{
    if (button == BOARD_BUTTON_PREVIOUS) {
        selected = selected ? selected - 1 : PRESET_COUNT - 1;
    } else if (button == BOARD_BUTTON_NEXT) {
        selected = (selected + 1) % PRESET_COUNT;
    } else {
        apply_preset(selected);
    }
    refresh();
}

void lights_ui_start(void)
{
    led_available = board_rgb_init() == ESP_OK;
    screen = lv_obj_create(NULL);
    app_theme_screen(screen);

    lv_obj_t *title = app_theme_label(screen, LV_SYMBOL_TINT "  RGB Lights", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 13);
    for (unsigned i = 0; i < PRESET_COUNT; ++i) {
        lv_obj_t *row = lv_obj_create(screen);
        rows[i] = row;
        lv_obj_remove_style_all(row);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(row, 174, 24);
        lv_obj_align(row, LV_ALIGN_TOP_LEFT, 14, 37 + 25 * i);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_set_style_border_width(row, 1, 0);

        lv_obj_t *swatch = lv_obj_create(row);
        lv_obj_remove_style_all(swatch);
        lv_obj_set_size(swatch, 10, 10);
        lv_obj_set_style_radius(swatch, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(presets[i].color), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_align(swatch, LV_ALIGN_LEFT_MID, 12, 0);

        lv_obj_t *name = app_theme_label(row, presets[i].name, false);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 33, 0);
    }
    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_remove_style_all(panel);
    lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(panel, 106, 136);
    lv_obj_align(panel, LV_ALIGN_TOP_RIGHT, -14, 39);
    lv_obj_set_style_bg_color(panel, lv_color_hex(APP_SURFACE), 0);
    lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(panel, 11, 0);
    lv_obj_t *caption = app_theme_label(panel, "Preview", true);
    lv_obj_align(caption, LV_ALIGN_BOTTOM_MID, 0, -14);
    preview = lv_obj_create(panel);
    lv_obj_remove_style_all(preview);
    lv_obj_set_size(preview, 54, 54);
    lv_obj_set_style_radius(preview, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(preview, LV_ALIGN_CENTER, 0, -11);
    status = app_theme_label(screen, "", false);
    lv_obj_align(status, LV_ALIGN_BOTTOM_LEFT, 14, -34);
    app_theme_toolbar(screen, "BOOT: Apply   Hold BOOT: Home");
    animation = lv_timer_create(animate, 40, NULL);
    lv_timer_pause(animation);
    refresh();

}

void lights_ui_open(void)
{
    app_theme_screen(screen);
    lv_screen_load(screen);
}
