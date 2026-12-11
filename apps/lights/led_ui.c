#include "led_ui.h"
#include "app_theme.h"
#include "system_settings.h"

static lv_obj_t *screen, *lens, *halo, *value, *toggle_track, *toggle_knob, *hint;
static bool ready, on, failed;

static lv_obj_t *shape(lv_obj_t *parent, int width, int height, int radius, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

static void refresh(void)
{
    lv_obj_set_style_bg_color(lens, lv_color_hex(on ? 0x459eff : 0x293f60), 0);
    lv_obj_set_style_bg_color(halo, lv_color_hex(on ? 0x1d4777 : 0x1c2c42), 0);
    lv_obj_set_style_border_color(halo, lv_color_hex(on ? 0x74bbff : 0x36506b), 0);
    lv_obj_set_style_bg_color(toggle_track, lv_color_hex(on ? 0x296fc8 : 0x3a4a62), 0);
    lv_obj_align(toggle_knob, on ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID, on ? -4 : 4, 0);
    if (!ready || failed) app_theme_localize(value, "LED error", "灯珠异常");
    else if (on) app_theme_localize(value, "On", "已开启");
    else app_theme_localize(value, "Off", "已关闭");
    if (!system_setting_get(SETTING_LANGUAGE)) lv_obj_set_style_text_font(value, app_theme_large_font(), 0);
}

static void create_screen(void)
{
    screen = lv_obj_create(NULL);
    lv_obj_t *title = app_theme_label(screen, "LED", false);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_18, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 15, 12);
    lv_obj_t *pin = app_theme_label(screen, "GPIO18", true);
    lv_obj_align(pin, LV_ALIGN_TOP_RIGHT, -15, 13);

    lv_obj_t *panel = shape(screen, 288, 145, 16, APP_SURFACE);
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 43);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(APP_BORDER), 0);
    halo = shape(panel, 91, 91, LV_RADIUS_CIRCLE, 0x1c2c42);
    lv_obj_set_style_border_width(halo, 2, 0);
    lv_obj_align(halo, LV_ALIGN_LEFT_MID, 22, 0);
    lens = shape(halo, 46, 46, LV_RADIUS_CIRCLE, 0x293f60);
    lv_obj_center(lens);
    lv_obj_t *shine = shape(lens, 14, 8, LV_RADIUS_CIRCLE, 0xbadeff);
    lv_obj_set_style_bg_opa(shine, LV_OPA_60, 0);
    lv_obj_align(shine, LV_ALIGN_TOP_LEFT, 10, 10);

    value = app_theme_label(panel, "", false);
    lv_obj_set_width(value, 140);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(value, LV_ALIGN_TOP_RIGHT, -13, 30);
    toggle_track = shape(panel, 76, 34, LV_RADIUS_CIRCLE, 0x3a4a62);
    lv_obj_align(toggle_track, LV_ALIGN_TOP_RIGHT, -45, 82);
    toggle_knob = shape(toggle_track, 26, 26, LV_RADIUS_CIRCLE, 0xf4faff);
    hint = app_theme_toolbar(screen, "");
}

void led_ui_open(void)
{
    if (!screen) create_screen();
    if (!ready) ready = board_user_led_init() == ESP_OK;
    app_theme_screen(screen);
    app_theme_localize(hint, "BOOT: Toggle   Hold BOOT: Home", "短按切换    长按返回");
    refresh();
    lv_screen_load(screen);
}

void led_ui_button(board_button_t button)
{
    if (button != BOARD_BUTTON_SELECT) return;
    if (!ready) ready = board_user_led_init() == ESP_OK;
    failed = !ready || board_user_led_set(!on) != ESP_OK;
    if (!failed) on = !on;
    refresh();
}
