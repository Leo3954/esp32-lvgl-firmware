#include "board_rgb.h"
#include "led_strip.h"
#include "led_strip_rmt.h"

static led_strip_handle_t strip;

esp_err_t board_rgb_init(void)
{
    if (strip) {
        return ESP_OK;
    }
    const led_strip_config_t pixel = {
        .strip_gpio_num = 48,
        .max_leds = 1,
        .led_model = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
    };
    const led_strip_rmt_config_t rmt = { .resolution_hz = 10000000 };
    esp_err_t err = led_strip_new_rmt_device(&pixel, &rmt, &strip);
    if (err == ESP_OK) {
        err = led_strip_clear(strip);
        if (err != ESP_OK) {
            led_strip_del(strip);
            strip = NULL;
        }
    }
    return err;
}

esp_err_t board_rgb_set(uint8_t red, uint8_t green, uint8_t blue)
{
    if (!strip) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = led_strip_set_pixel(strip, 0, red, green, blue);
    return err == ESP_OK ? led_strip_refresh(strip) : err;
}
