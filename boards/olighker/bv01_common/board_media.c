#include "board_media.h"
#include "driver/i2s_std.h"
#include "driver/sdspi_host.h"
#include "driver/spi_master.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

static i2s_chan_handle_t speaker;
static i2s_chan_handle_t microphone;

esp_err_t board_storage_mount(const char *path)
{
    const spi_bus_config_t bus = {
        .mosi_io_num = GPIO_NUM_9,
        .miso_io_num = GPIO_NUM_13,
        .sclk_io_num = GPIO_NUM_40,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096,
    };
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        return err;
    }
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    host.max_freq_khz = 4000;
    sdspi_device_config_t device = SDSPI_DEVICE_CONFIG_DEFAULT();
    device.host_id = SPI2_HOST;
    device.gpio_cs = GPIO_NUM_14;
    const esp_vfs_fat_mount_config_t mount = { .max_files = 3 };
    sdmmc_card_t *card;
    err = esp_vfs_fat_sdspi_mount(path, &host, &device, &mount, &card);
    if (err != ESP_OK) {
        spi_bus_free(SPI2_HOST);
    }
    return err;
}

enum { SPEAKER_DMA_BUFFERS = 12, SPEAKER_DMA_FRAMES = 256 };

esp_err_t board_audio_open(uint32_t sample_rate)
{
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = SPEAKER_DMA_BUFFERS;
    channel.dma_frame_num = SPEAKER_DMA_FRAMES;
    channel.auto_clear_after_cb = true;
    esp_err_t err = i2s_new_channel(&channel, &speaker, NULL);
    if (err != ESP_OK) {
        return err;
    }
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = GPIO_NUM_15,
            .ws = GPIO_NUM_16,
            .dout = GPIO_NUM_7,
            .din = I2S_GPIO_UNUSED,
        },
    };
    config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    err = i2s_channel_init_std_mode(speaker, &config);
    if (err == ESP_OK) {
        err = i2s_channel_enable(speaker);
    }
    if (err != ESP_OK) {
        i2s_del_channel(speaker);
        speaker = NULL;
    }
    return err;
}

esp_err_t board_audio_write(const int32_t *samples, size_t frames)
{
    size_t written = 0;
    size_t bytes = frames * sizeof(*samples);
    esp_err_t err = i2s_channel_write(speaker, samples, bytes, &written, 250);
    return err == ESP_OK && written != bytes ? ESP_FAIL : err;
}

esp_err_t board_audio_drain(void)
{
    static const int32_t silence[SPEAKER_DMA_FRAMES];
    // Flush a full ring and the descriptor that may hold the end of the track.
    for (unsigned i = 0; i <= SPEAKER_DMA_BUFFERS; ++i) {
        esp_err_t err = board_audio_write(silence, SPEAKER_DMA_FRAMES);
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}

void board_audio_close(void)
{
    i2s_channel_disable(speaker);
    i2s_del_channel(speaker);
    speaker = NULL;
}

esp_err_t board_mic_open(uint32_t sample_rate)
{
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    esp_err_t err = i2s_new_channel(&channel, NULL, &microphone);
    if (err != ESP_OK) {
        return err;
    }
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = GPIO_NUM_5,
            .ws = GPIO_NUM_4,
            .dout = I2S_GPIO_UNUSED,
            .din = GPIO_NUM_6,
        },
    };
    config.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;
    err = i2s_channel_init_std_mode(microphone, &config);
    if (err == ESP_OK) {
        err = i2s_channel_enable(microphone);
    }
    if (err != ESP_OK) {
        i2s_del_channel(microphone);
        microphone = NULL;
    }
    return err;
}

esp_err_t board_mic_read(int16_t *samples, size_t count)
{
    int32_t raw[128];
    while (count) {
        size_t block = count < 128 ? count : 128;
        size_t bytes = block * sizeof(*raw);
        size_t actual = 0;
        esp_err_t err = i2s_channel_read(microphone, raw, bytes, &actual, 200);
        if (err != ESP_OK || actual != bytes) {
            return err == ESP_OK ? ESP_FAIL : err;
        }
        for (size_t i = 0; i < block; ++i) {
            int32_t value = raw[i] / 4096;
            if (value > INT16_MAX) {
                value = INT16_MAX;
            } else if (value < INT16_MIN) {
                value = INT16_MIN;
            }
            samples[i] = (int16_t)value;
        }
        samples += block;
        count -= block;
    }
    return ESP_OK;
}

void board_mic_close(void)
{
    i2s_channel_disable(microphone);
    i2s_del_channel(microphone);
    microphone = NULL;
}
