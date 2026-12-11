#include "board.h"
#include "board_display.h"
#include "board_rgb.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_check.h"
#include "esp_sleep.h"

static const char *TAG = "board";
static const gpio_num_t user_led = GPIO_NUM_18;
static const gpio_num_t buttons[BOARD_BUTTON_COUNT] = {
    [BOARD_BUTTON_PREVIOUS] = GPIO_NUM_10,
    [BOARD_BUTTON_NEXT] = GPIO_NUM_39,
    [BOARD_BUTTON_SELECT] = GPIO_NUM_0,
};

esp_err_t board_start(void)
{
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) {
        rtc_gpio_deinit(GPIO_NUM_8);
    }
    ESP_RETURN_ON_ERROR(board_display_prepare(), TAG, "Display GPIO");
    gpio_deep_sleep_hold_dis();
    for (unsigned i = 0; i < BOARD_BUTTON_COUNT; ++i) {
        ESP_RETURN_ON_ERROR(gpio_set_direction(buttons[i], GPIO_MODE_INPUT), TAG, "Button GPIO");
    }
    ESP_RETURN_ON_ERROR(gpio_set_direction(GPIO_NUM_8, GPIO_MODE_INPUT), TAG, "PGOOD GPIO");
    ESP_RETURN_ON_ERROR(gpio_set_direction(GPIO_NUM_1, GPIO_MODE_INPUT), TAG, "CHG GPIO");

    return board_display_start();
}

bool board_button_pressed(board_button_t button)
{
    return (unsigned)button < BOARD_BUTTON_COUNT && gpio_get_level(buttons[button]) == 0;
}

bool board_power_input_good(void)
{
    return gpio_get_level(GPIO_NUM_8) == 0;
}

bool board_power_charging(void)
{
    return gpio_get_level(GPIO_NUM_1) == 0;
}

esp_err_t board_sleep_until_usb(void)
{
    if (board_power_input_good()) return ESP_ERR_INVALID_STATE;
    ESP_RETURN_ON_ERROR(esp_sleep_enable_ext1_wakeup_io(1ULL << GPIO_NUM_8, ESP_EXT1_WAKEUP_ANY_LOW),
                        TAG, "USB wakeup");
    board_rgb_set(0, 0, 0);
    board_user_led_set(false);
    esp_err_t display_err = board_set_backlight_percent(0);
    if (display_err != ESP_OK) ESP_LOGW(TAG, "Display off: %s", esp_err_to_name(display_err));
    gpio_deep_sleep_hold_en();
    esp_err_t err = esp_deep_sleep_try_to_start();
    gpio_deep_sleep_hold_dis();
    rtc_gpio_deinit(GPIO_NUM_8);
    gpio_set_direction(GPIO_NUM_8, GPIO_MODE_INPUT);
    esp_sleep_disable_ext1_wakeup_io(1ULL << GPIO_NUM_8);
    return err;
}

esp_err_t board_user_led_init(void)
{
    ESP_RETURN_ON_ERROR(gpio_set_level(user_led, 0), TAG, "User LED level");
    return gpio_set_direction(user_led, GPIO_MODE_OUTPUT);
}

esp_err_t board_user_led_set(bool on)
{
    return gpio_set_level(user_led, on);
}
