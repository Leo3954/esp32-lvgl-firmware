#include "diagnostics.h"
#include "board.h"
#include "lvgl.h"

static const char *const key_labels[BOARD_BUTTON_COUNT] = { "VOL+", "VOL-", "BOOT" };
static unsigned stable_samples[BOARD_BUTTON_COUNT];
static bool pressed[BOARD_BUTTON_COUNT];

static void poll_buttons(lv_timer_t *timer)
{
    lv_obj_t *status = lv_timer_get_user_data(timer);
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        bool sample = board_button_pressed(i);
        if (sample == pressed[i]) {
            stable_samples[i] = 0;
        } else if (++stable_samples[i] == 3) {
            pressed[i] = sample;
            stable_samples[i] = 0;
            if (sample) {
                lv_label_set_text_fmt(status, "Key pressed: %s", key_labels[i]);
            }
        }
    }
}

void diagnostics_start(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "OLIGHKER 2.8-inch LCD diagnostics");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 22);

    const uint32_t colors[] = { 0xff0000, 0x00ff00, 0x0000ff };
    for (unsigned i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i) {
        lv_obj_t *swatch = lv_obj_create(screen);
        lv_obj_remove_style_all(swatch);
        lv_obj_set_size(swatch, 70, 48);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(colors[i]), 0);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, 0);
        lv_obj_align(swatch, LV_ALIGN_CENTER, 80 * (int)i - 80, 0);
    }

    lv_obj_t *status = lv_label_create(screen);
    lv_label_set_text(status, "Press VOL+, VOL-, or BOOT");
    lv_obj_align(status, LV_ALIGN_BOTTOM_MID, 0, -27);
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        pressed[i] = board_button_pressed(i);
    }
    lv_timer_create(poll_buttons, 10, status);
}
