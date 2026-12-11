#include "power_monitor.h"
#include "battery_estimate.h"
#include "board.h"
#include "board_battery.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { POLL_MS = 100, USB_DEBOUNCE = 3, CHARGE_DEBOUNCE = 10, TICKS_PER_SAMPLE = 1000 / POLL_MS };
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static power_status_t published;

typedef struct {
    bool value;
    unsigned count;
} input_filter_t;

static bool debounce(input_filter_t *input, bool level, unsigned samples)
{
    if (level == input->value) {
        input->count = 0;
    } else if (++input->count >= samples) {
        input->value = level;
        input->count = 0;
    }
    return input->value;
}

static void publish(power_status_t next)
{
    portENTER_CRITICAL(&lock);
    if (published.source != next.source || published.estimate_valid != next.estimate_valid ||
        published.percent != next.percent || published.millivolts != next.millivolts || published.low != next.low) {
        next.revision = published.revision + 1;
        published = next;
    }
    portEXIT_CRITICAL(&lock);
}

static void monitor_task(void *arg)
{
    (void)arg;
    esp_err_t err = board_battery_init();
    bool adc_ready = err == ESP_OK;
    if (!adc_ready) {
        ESP_LOGW("power", "Battery ADC unavailable: %s", esp_err_to_name(err));
    }
    input_filter_t usb = { .value = board_power_input_good() };
    input_filter_t charge = {0};
    battery_estimate_t model = {0};
    bool low = false;
    unsigned ticks = TICKS_PER_SAMPLE - 1;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        bool has_usb = debounce(&usb, board_power_input_good(), USB_DEBOUNCE);
        if (!has_usb) {
            charge = (input_filter_t){0};
        }
        bool charging = has_usb && debounce(&charge, board_power_charging(), CHARGE_DEBOUNCE);
        power_source_t source = !has_usb ? POWER_BATTERY : charging ? POWER_CHARGING : POWER_USB;
        if (++ticks >= TICKS_PER_SAMPLE) {
            ticks = 0;
            uint16_t mv = 0;
            bool valid = adc_ready && board_battery_read_mv(&mv) == ESP_OK;
            battery_estimate_sample(&model, source, valid, mv);
        }
        low = source == POWER_BATTERY && model.ready && model.percent <= (low ? 18 : 15);
        publish((power_status_t){
            .source = source, .estimate_valid = model.ready, .percent = model.percent, .low = low,
            .millivolts = (uint16_t)(((model.voltage_q8 + 1280) / 2560) * 10),
        });
        xTaskDelayUntil(&wake, pdMS_TO_TICKS(POLL_MS));
    }
}

void power_monitor_start(void)
{
    if (xTaskCreate(monitor_task, "power_monitor", 3072, NULL, 2, NULL) != pdPASS) {
        ESP_LOGW("power", "Power monitor task unavailable");
    }
}

power_status_t power_monitor_status(void)
{
    portENTER_CRITICAL(&lock);
    power_status_t snapshot = published;
    portEXIT_CRITICAL(&lock);
    return snapshot;
}
