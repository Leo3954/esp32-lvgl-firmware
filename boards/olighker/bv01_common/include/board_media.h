#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t board_storage_mount(const char *path);
esp_err_t board_audio_open(uint32_t sample_rate);
esp_err_t board_audio_write(const int32_t *samples, size_t frames);
esp_err_t board_audio_drain(void);
void board_audio_close(void);
esp_err_t board_mic_open(uint32_t sample_rate);
esp_err_t board_mic_read(int16_t *samples, size_t count);
void board_mic_close(void);
