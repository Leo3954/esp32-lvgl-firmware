#include "alarm.h"
#include "board_media.h"
#include "pcm_output.h"

enum { RATE = 16000, BLOCK_FRAMES = 160, ON_BLOCKS = 15, CYCLE_BLOCKS = 24, PULSES = 3 };

esp_err_t alarm_play(bool (*ringing)(void))
{
    static const int16_t wave[] = {
        0, 1339, 2475, 3234, 3500, 3234, 2475, 1339,
        0, -1339, -2475, -3234, -3500, -3234, -2475, -1339,
    };
    esp_err_t err = board_audio_open(RATE);
    if (err != ESP_OK) {
        return err;
    }
    int32_t output[BLOCK_FRAMES];
    for (unsigned block = 0; block < CYCLE_BLOCKS * PULSES && err == ESP_OK &&
                             (!ringing || ringing()); ++block) {
        unsigned in_pulse = block % CYCLE_BLOCKS;
        unsigned note = ringing && block / CYCLE_BLOCKS % 2 ? 3 : 4;
        for (unsigned i = 0; i < BLOCK_FRAMES; ++i) {
            int16_t sample = 0;
            if (in_pulse < ON_BLOCKS) {
                unsigned edge = in_pulse * BLOCK_FRAMES + i;
                unsigned until_end = ON_BLOCKS * BLOCK_FRAMES - 1 - edge;
                edge = edge < until_end ? edge : until_end;
                edge = edge < BLOCK_FRAMES ? edge : BLOCK_FRAMES;
                unsigned wave_index = (in_pulse * BLOCK_FRAMES + i) * note / 4 % 16;
                sample = (int32_t)wave[wave_index] * (int32_t)edge / BLOCK_FRAMES;
                if (ringing) sample = sample * 3 / 2;
            }
            output[i] = (int32_t)sample * 65536;
        }
        err = board_audio_write(output, BLOCK_FRAMES);
    }
    if (err == ESP_OK && (!ringing || ringing()) && pcm_drain() != MEDIA_READY) {
        err = ESP_FAIL;
    }
    board_audio_close();
    return err;
}
