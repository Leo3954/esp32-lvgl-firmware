#include "board.h"
#include "board_display.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lvgl_port.h"

enum { WIDTH = 128, HEIGHT = 64, OLED_ADDRESS = 0x3c, OLED_CONTRAST_COMMAND = 0x81 };
static const char *TAG = "oled242";
static esp_lcd_panel_io_handle_t io;
static esp_lcd_panel_handle_t panel;

esp_err_t board_display_prepare(void)
{
    return ESP_OK;
}

esp_err_t board_display_start(void)
{
    i2c_master_bus_handle_t i2c = NULL;
    const i2c_master_bus_config_t bus = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_41,
        .scl_io_num = GPIO_NUM_42,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus, &i2c), TAG, "OLED I2C bus");
    ESP_RETURN_ON_ERROR(i2c_master_probe(i2c, OLED_ADDRESS, 100), TAG, "OLED not found at 0x3c");
    const esp_lcd_panel_io_i2c_config_t io_config = {
        .dev_addr = OLED_ADDRESS,
        .scl_speed_hz = 400000,
        .control_phase_bytes = 1,
        .dc_bit_offset = 6,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(i2c, &io_config, &io), TAG, "OLED I2C IO");
    esp_lcd_panel_ssd1306_config_t oled = { .height = HEIGHT };
    const esp_lcd_panel_dev_config_t config = {
        .reset_gpio_num = GPIO_NUM_NC,
        .bits_per_pixel = 1,
        .vendor_config = &oled,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ssd1306(io, &config, &panel), TAG, "SSD1309 compatible panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "OLED reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "OLED init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel, false), TAG, "OLED polarity");

    const lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port), TAG, "LVGL init");
    const lvgl_port_display_cfg_t display = {
        .io_handle = io, .panel_handle = panel,
        .buffer_size = WIDTH * HEIGHT, .hres = WIDTH, .vres = HEIGHT,
        .monochrome = true, .color_format = LV_COLOR_FORMAT_I1,
        .rotation = { .mirror_x = true, .mirror_y = true },
        .flags = { .full_refresh = true },
    };
    ESP_RETURN_ON_FALSE(lvgl_port_add_disp(&display) != NULL, ESP_FAIL, TAG, "OLED display registration");
    ESP_LOGI(TAG, "SSD1309 at 0x%02x", (unsigned)OLED_ADDRESS);
    return ESP_OK;
}

esp_err_t board_set_backlight_percent(unsigned percent)
{
    if (percent > 100) return ESP_ERR_INVALID_ARG;
    if (!percent) return esp_lcd_panel_disp_on_off(panel, false);
    uint8_t contrast = 16 + (percent * 239U) / 100U;
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_tx_param(io, OLED_CONTRAST_COMMAND, &contrast, sizeof(contrast)), TAG, "OLED contrast");
    return esp_lcd_panel_disp_on_off(panel, true);
}

esp_err_t board_enable_backlight(void)
{
    return esp_lcd_panel_disp_on_off(panel, true);
}
