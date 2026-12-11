#include "mp3.h"
#include "board_media.h"
#include "pcm_output.h"
#include "esp_audio_simple_dec.h"
#include "esp_mp3_dec.h"
#include "esp_log.h"
#include <stdlib.h>
#include <string.h>

static const char *TAG = "mp3";

typedef struct {
    uint8_t input[4096];
    int16_t pcm[1152 * 2];
    esp_audio_simple_dec_info_t info;
    bool speaker_open;
} mp3_stream_t;

static bool find_audio(FILE *file, long *remaining)
{
    uint8_t header[10];
    if (fseek(file, 0, SEEK_END) != 0) {
        return false;
    }
    long end = ftell(file);
    if (end < (long)sizeof(header) || fseek(file, 0, SEEK_SET) != 0 ||
        fread(header, 1, sizeof(header), file) != sizeof(header)) {
        return false;
    }

    long start = 0;
    if (memcmp(header, "ID3", 3) == 0) {
        uint32_t tag_size = 0;
        for (unsigned i = 6; i < sizeof(header); ++i) {
            if (header[i] & 0x80) {
                return false;
            }
            tag_size = (tag_size << 7) | header[i];
        }
        start = 10 + tag_size;
        if (header[3] == 4 && (header[5] & 0x10)) {
            start += 10;
        }
    }

    if (end >= 128 && fseek(file, end - 128, SEEK_SET) == 0 &&
        fread(header, 1, 3, file) == 3 && memcmp(header, "TAG", 3) == 0) {
        end -= 128;
    }
    *remaining = end - start;
    return *remaining > 0 && fseek(file, start, SEEK_SET) == 0;
}

static media_state_t play_pcm(mp3_stream_t *stream, esp_audio_simple_dec_handle_t decoder,
                              size_t decoded_bytes)
{
    if (!stream->speaker_open) {
        if (esp_audio_simple_dec_get_info(decoder, &stream->info) != ESP_AUDIO_ERR_OK ||
            stream->info.bits_per_sample != 16 ||
            (stream->info.channel != 1 && stream->info.channel != 2) ||
            stream->info.sample_rate < 8000 || stream->info.sample_rate > 48000) {
            return MEDIA_UNSUPPORTED;
        }
        if (board_audio_open(stream->info.sample_rate) != ESP_OK) {
            return MEDIA_AUDIO_ERROR;
        }
        pcm_start(stream->info.sample_rate);
        stream->speaker_open = true;
        ESP_LOGI(TAG, "%lu Hz, %u channels", (unsigned long)stream->info.sample_rate, stream->info.channel);
    }
    size_t frame_bytes = stream->info.channel * sizeof(stream->pcm[0]);
    if (decoded_bytes > sizeof(stream->pcm) || decoded_bytes % frame_bytes != 0) {
        return MEDIA_UNSUPPORTED;
    }
    return pcm_write_mono(stream->pcm, decoded_bytes / frame_bytes, stream->info.channel);
}

static media_state_t decode_mp3(FILE *file, long remaining, mp3_stream_t *stream,
                                esp_audio_simple_dec_handle_t decoder, bool (*should_stop)(void))
{
    while (remaining > 0 && !should_stop()) {
        size_t bytes = remaining < (long)sizeof(stream->input) ? (size_t)remaining : sizeof(stream->input);
        if (fread(stream->input, 1, bytes, file) != bytes) {
            return MEDIA_READ_ERROR;
        }
        remaining -= bytes;
        esp_audio_simple_dec_raw_t raw = { .buffer = stream->input, .len = bytes, .eos = remaining == 0 };
        unsigned consecutive_no_consume = 0;
        while (raw.len && !should_stop()) {
            esp_audio_simple_dec_out_t frame = { .buffer = (uint8_t *)stream->pcm, .len = sizeof(stream->pcm) };
            raw.consumed = 0;
            esp_audio_err_t err = esp_audio_simple_dec_process(decoder, &raw, &frame);
            if (err != ESP_AUDIO_ERR_OK || raw.consumed > raw.len) {
                ESP_LOGW(TAG, "Decode error %d (input %lu, used %lu)", err,
                         (unsigned long)raw.len, (unsigned long)raw.consumed);
                return MEDIA_UNSUPPORTED;
            }
            if (raw.consumed == 0) {
                if (frame.decoded_size == 0 || ++consecutive_no_consume > 1) {
                    return MEDIA_UNSUPPORTED;
                }
            } else {
                consecutive_no_consume = 0;
            }
            if (frame.decoded_size) {
                media_state_t result = play_pcm(stream, decoder, frame.decoded_size);
                if (result != MEDIA_READY) {
                    return result;
                }
            }
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
        }
    }
    if (should_stop()) {
        return MEDIA_READY;
    }
    return stream->speaker_open ? pcm_drain() : MEDIA_UNSUPPORTED;
}

media_state_t mp3_play(FILE *file, bool (*should_stop)(void))
{
    long remaining;
    if (!find_audio(file, &remaining)) {
        return MEDIA_UNSUPPORTED;
    }
    esp_audio_err_t err = esp_mp3_dec_register();
    if (err != ESP_AUDIO_ERR_OK && err != ESP_AUDIO_ERR_ALREADY_EXIST) {
        ESP_LOGW(TAG, "MP3 decoder registration failed: %d", err);
        return MEDIA_AUDIO_ERROR;
    }
    esp_audio_simple_dec_cfg_t config = { .dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_MP3 };
    esp_audio_simple_dec_handle_t decoder;
    err = esp_audio_simple_dec_open(&config, &decoder);
    if (err != ESP_AUDIO_ERR_OK) {
        ESP_LOGW(TAG, "MP3 decoder open failed: %d", err);
        return MEDIA_AUDIO_ERROR;
    }
    mp3_stream_t *stream = calloc(1, sizeof(*stream));
    media_state_t result = MEDIA_AUDIO_ERROR;
    if (stream) {
        result = decode_mp3(file, remaining, stream, decoder, should_stop);
        if (stream->speaker_open) {
            board_audio_close();
        }
        free(stream);
    }
    esp_audio_simple_dec_close(decoder);
    return result;
}
