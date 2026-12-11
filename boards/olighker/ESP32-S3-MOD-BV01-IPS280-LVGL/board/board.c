#include "board.h"
#include "board_display.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_io_spi.h"
#include "esp_lvgl_port.h"

static const char *TAG = "board";

enum {
    LCD_WIDTH = 320,
    LCD_HEIGHT = 240,
    LCD_BUFFER_PIXELS = LCD_WIDTH * 24,
};

static const gpio_num_t backlight = GPIO_NUM_47;
esp_err_t board_display_prepare(void)
{
    ESP_RETURN_ON_ERROR(gpio_set_level(backlight, 0), TAG, "Backlight level");
    return gpio_set_direction(backlight, GPIO_MODE_OUTPUT);
}

esp_err_t board_display_start(void)
{
    const spi_bus_config_t bus = {
        .mosi_io_num = GPIO_NUM_11,
        .miso_io_num = -1,
        .sclk_io_num = GPIO_NUM_12,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_BUFFER_PIXELS * sizeof(uint16_t),
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "LCD SPI bus");

    esp_lcd_panel_io_handle_t io = NULL;
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = GPIO_NUM_17,
        .dc_gpio_num = GPIO_NUM_21,
        .spi_mode = 3,
        .pclk_hz = 18000000,
        .trans_queue_depth = 10,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &io), TAG, "LCD SPI IO");

    esp_lcd_panel_handle_t panel = NULL;
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = GPIO_NUM_38,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io, &panel_config, &panel), TAG, "ST7789 create");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "ST7789 reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "ST7789 init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel, true), TAG, "ST7789 color inversion");

    const lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port), TAG, "LVGL port init");
    const lvgl_port_display_cfg_t display = {
        .io_handle = io,
        .panel_handle = panel,
        .buffer_size = LCD_BUFFER_PIXELS,
        .double_buffer = true,
        .hres = LCD_WIDTH,
        .vres = LCD_HEIGHT,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = { .swap_xy = true, .mirror_x = false, .mirror_y = true },
        .flags = { .buff_dma = true, .swap_bytes = true },
    };
    ESP_RETURN_ON_FALSE(lvgl_port_add_disp(&display) != NULL, ESP_FAIL, TAG, "LVGL display registration");
    return esp_lcd_panel_disp_on_off(panel, true);
}

esp_err_t board_enable_backlight(void)
{
    return gpio_set_level(backlight, 1);
}

esp_err_t board_set_backlight_percent(unsigned percent)
{
    static bool pwm_started;
    if (percent > 100) {
        return ESP_ERR_INVALID_ARG;
    }
    uint32_t duty = (percent * 1023U + 50U) / 100U;
    if (pwm_started) {
        // The LVGL task is the sole PWM writer. Fixed duty changes do not need the fade driver.
        esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
        return err == ESP_OK ? ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0) : err;
    }
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "Backlight PWM timer");
    const ledc_channel_config_t channel = {
        .gpio_num = backlight, .speed_mode = LEDC_LOW_SPEED_MODE, .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0, .duty = duty,
    };
    esp_err_t err = ledc_channel_config(&channel);
    if (err != ESP_OK) {
        gpio_reset_pin(backlight);
        gpio_set_level(backlight, 1);
        gpio_set_direction(backlight, GPIO_MODE_OUTPUT);
        return err;
    }
    pwm_started = true;
    return ESP_OK;
}
