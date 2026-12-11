#include "oled_lights.h"
#include "board_rgb.h"
#include "material_symbols.h"
#include <stdio.h>
#include <string.h>

static const struct {
    const char *name;
    uint8_t red, green, blue;
} presets[] = {
    {"Off",     0,  0,  0},
    {"Red",    48,  0,  0},
    {"Green",   0, 48,  0},
    {"Blue",    0,  0, 48},
    {"White",  32, 32, 32},
    {"Breathe", 0, 36, 32},
};
enum { PRESET_COUNT = sizeof(presets) / sizeof(presets[0]), BREATHE = PRESET_COUNT - 1 };
static unsigned selected = 1, active;
static uint32_t last_update, breathe_start;
static bool available, failed;

static bool set_preset(unsigned index, unsigned level)
{
    return board_rgb_set(presets[index].red * level / 255,
                         presets[index].green * level / 255,
                         presets[index].blue * level / 255) == ESP_OK;
}

void oled_lights_start(void)
{
    available = board_rgb_init() == ESP_OK;
}

void oled_lights_off(void)
{
    if (available && active) failed = !set_preset(0, 0);
    active = 0;
}

void oled_lights_button(board_button_t key, uint32_t now)
{
    if (key != BOARD_BUTTON_SELECT) {
        selected = (selected + (key == BOARD_BUTTON_PREVIOUS ? PRESET_COUNT - 1 : 1)) % PRESET_COUNT;
        return;
    }
    if (!available) return;
    unsigned preset = selected == active ? 0 : selected;
    failed = !set_preset(preset, preset == BREATHE ? 0 : 255);
    if (!failed) {
        active = preset;
        breathe_start = last_update = now;
    }
}

void oled_lights_tick(uint32_t now)
{
    if (active != BREATHE || failed || now - last_update < 40) return;
    last_update = now;
    uint32_t phase = (now - breathe_start) % 2400;
    uint32_t ramp = phase < 1200 ? phase : 2400 - phase;
    failed = !set_preset(BREATHE, ramp * 255 / 1200);
}

void oled_lights_text(oled_app_text_t *text)
{
    strcpy(text->title, MATERIAL_SYMBOLS_BRIGHTNESS_6 " WS2812B");
    snprintf(text->primary, sizeof(text->primary), "< %s >", presets[selected].name);
    if (!available || failed) strcpy(text->detail, "LED unavailable");
    else snprintf(text->detail, sizeof(text->detail), "Output: %s", presets[active].name);
    strcpy(text->hint, active && active == selected ? "BOOT: Turn off" : "BOOT: Apply");
}
