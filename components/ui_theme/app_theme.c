#include "app_theme.h"
#include "system_settings.h"

extern const lv_font_t desktop_hans_font;

const lv_font_t *app_theme_text_font(void)
{
    return &lv_font_montserrat_16;
}

uint32_t app_theme_background(void)
{
    return system_setting_get(SETTING_THEME) ? 0x172820 : APP_BG;
}

void app_theme_localize(lv_obj_t *label, const char *english, const char *chinese)
{
    bool use_chinese = system_setting_get(SETTING_LANGUAGE) && chinese;
    const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
    if (font == &desktop_hans_font) font = app_theme_text_font();
    lv_obj_set_style_text_font(label, use_chinese ? &desktop_hans_font : font, 0);
    lv_label_set_text(label, use_chinese ? chinese : english);
}

const lv_font_t *app_theme_large_font(void)
{
#if LV_FONT_MONTSERRAT_28
    return &lv_font_montserrat_28;
#else
    return LV_FONT_DEFAULT;
#endif
}

void app_theme_screen(lv_obj_t *screen)
{
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(app_theme_background()), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(APP_TEXT), 0);
}

lv_obj_t *app_theme_label(lv_obj_t *parent, const char *text, bool subdued)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, app_theme_text_font(), 0);
    lv_obj_set_style_text_opa(label, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(subdued ? APP_MUTED : APP_TEXT), 0);
    return label;
}

lv_obj_t *app_theme_toolbar(lv_obj_t *screen, const char *text)
{
    lv_obj_t *bar = lv_obj_create(screen);
    lv_obj_remove_style_all(bar);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(bar, 296, 28);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -5);
    lv_obj_set_style_bg_color(bar, lv_color_hex(APP_SURFACE), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar, 8, 0);
    lv_obj_t *label = app_theme_label(bar, text, true);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    lv_obj_center(label);
    return label;
}

lv_obj_t *app_theme_tile(lv_obj_t *parent, const char *symbol, uint32_t top, uint32_t bottom)
{
    lv_obj_t *tile = lv_obj_create(parent);
    lv_obj_remove_style_all(tile);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(tile, 52, 51);
    lv_obj_set_style_radius(tile, 14, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(tile, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(tile, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tile, 1, 0);
    lv_obj_set_style_border_color(tile, lv_color_white(), 0);
    lv_obj_set_style_border_opa(tile, LV_OPA_40, 0);

    lv_obj_t *sheen = lv_obj_create(tile);
    lv_obj_remove_style_all(sheen);
    lv_obj_remove_flag(sheen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(sheen, 46, 23);
    lv_obj_align(sheen, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_radius(sheen, 11, 0);
    lv_obj_set_style_bg_color(sheen, lv_color_white(), 0);
    lv_obj_set_style_bg_grad_color(sheen, lv_color_white(), 0);
    lv_obj_set_style_bg_grad_dir(sheen, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(sheen, LV_OPA_50, 0);
    lv_obj_set_style_bg_grad_opa(sheen, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(sheen, LV_OPA_COVER, 0);

    if (symbol) {
        lv_obj_t *shadow = app_theme_label(tile, symbol, false);
        lv_obj_set_style_text_font(shadow, app_theme_large_font(), 0);
        lv_obj_set_style_text_color(shadow, lv_color_hex(0x17314f), 0);
        lv_obj_set_style_text_opa(shadow, LV_OPA_40, 0);
        lv_obj_align(shadow, LV_ALIGN_CENTER, 0, 1);

        lv_obj_t *icon = app_theme_label(tile, symbol, false);
        lv_obj_set_style_text_font(icon, app_theme_large_font(), 0);
        lv_obj_set_style_text_color(icon, lv_color_white(), 0);
        lv_obj_center(icon);
    }
    return tile;
}
