#include "board_battery.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

// GPIO2 = ADC1 CH1. The two 100 kOhm divider resistors halve VBAT.
enum { SAMPLES = 9, VBAT_TRIM_MV = 0 };
static const adc_channel_t channel = ADC_CHANNEL_1;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t calibration;

esp_err_t board_battery_init(void)
{
    const adc_oneshot_unit_init_cfg_t unit = { .unit_id = ADC_UNIT_1 };
    esp_err_t err = adc_oneshot_new_unit(&unit, &adc);
    if (err != ESP_OK) {
        return err;
    }
    const adc_oneshot_chan_cfg_t config = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
    err = adc_oneshot_config_channel(adc, channel, &config);
    if (err == ESP_OK) {
        const adc_cali_curve_fitting_config_t curve = {
            .unit_id = ADC_UNIT_1, .chan = channel, .atten = config.atten, .bitwidth = config.bitwidth,
        };
        err = adc_cali_create_scheme_curve_fitting(&curve, &calibration);
    }
    if (err != ESP_OK) {
        adc_oneshot_del_unit(adc);
        adc = NULL;
    }
    return err;
}

esp_err_t board_battery_read_mv(uint16_t *millivolts)
{
    int sorted[SAMPLES];
    for (unsigned i = 0; i < SAMPLES; ++i) {
        int sample;
        esp_err_t err = adc_oneshot_get_calibrated_result(adc, calibration, channel, &sample);
        if (err != ESP_OK) {
            return err;
        }
        unsigned j = i;
        for (; j > 0 && sorted[j - 1] > sample; --j) {
            sorted[j] = sorted[j - 1];
        }
        sorted[j] = sample;
    }
    int mv = 2 * sorted[SAMPLES / 2] + VBAT_TRIM_MV;
    if (mv < 2200 || mv > 4400) {
        return ESP_ERR_INVALID_RESPONSE;
    }
    *millivolts = (uint16_t)mv;
    return ESP_OK;
}
