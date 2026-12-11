#include "recording.h"
#include "board_media.h"
#include "pcm_output.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

enum { RATE = 16000, MAX_SECONDS = 60, SAMPLES_PER_BLOCK = 256, MAX_NUMBER = 9999 };
static uint32_t catalog[MAX_NUMBER / 32 + 1];
static size_t catalog_size;
static portMUX_TYPE catalog_lock = portMUX_INITIALIZER_UNLOCKED;

static void catalog_update(unsigned number, bool exists)
{
    uint32_t mask = UINT32_C(1) << (number % 32);
    portENTER_CRITICAL(&catalog_lock);
    uint32_t *word = &catalog[number / 32];
    if (exists && !(*word & mask)) {
        *word |= mask;
        ++catalog_size;
    } else if (!exists && (*word & mask)) {
        *word &= ~mask;
        --catalog_size;
    }
    portEXIT_CRITICAL(&catalog_lock);
}

size_t media_recording_count(void)
{
    portENTER_CRITICAL(&catalog_lock);
    size_t size = catalog_size;
    portEXIT_CRITICAL(&catalog_lock);
    return size;
}

unsigned media_recording_at(size_t index)
{
    unsigned number = 0;
    portENTER_CRITICAL(&catalog_lock);
    if (index < catalog_size) {
        for (int i = MAX_NUMBER / 32; i >= 0; --i) {
            uint32_t word = catalog[i];
            size_t count = __builtin_popcount(word);
            if (index >= count) {
                index -= count;
                continue;
            }
            unsigned bit;
            do {
                bit = 31 - __builtin_clz(word);
                word &= ~(UINT32_C(1) << bit);
            } while (index--);
            number = i * 32 + bit;
            break;
        }
    }
    portEXIT_CRITICAL(&catalog_lock);
    return number;
}

void recording_path(char path[RECORDING_PATH_SIZE], unsigned number)
{
    snprintf(path, RECORDING_PATH_SIZE, RECORDING_DIR "/REC%04u.WAV", number);
}

void recording_catalog_scan(void)
{
    DIR *dir = opendir(RECORDING_DIR);
    if (!dir) return;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        const char *name = entry->d_name;
        if (entry->d_type != DT_REG || strlen(name) != 11 ||
            strncasecmp(name, "REC", 3) != 0 || strcasecmp(name + 7, ".WAV") != 0 ||
            strspn(name + 3, "0123456789") != 4) {
            continue;
        }
        unsigned number = 0;
        for (unsigned i = 3; i < 7; ++i) {
            number = number * 10 + (unsigned)(name[i] - '0');
        }
        if (number) catalog_update(number, true);
    }
    closedir(dir);
}

bool recording_delete(unsigned number)
{
    if (number == 0 || number > MAX_NUMBER) return false;
    char path[RECORDING_PATH_SIZE];
    recording_path(path, number);
    if (unlink(path) != 0) {
        if (errno == ENOENT) catalog_update(number, false);
        else ESP_LOGW("recorder", "Cannot delete %s: %s", path, strerror(errno));
        return false;
    }
    catalog_update(number, false);
    return true;
}

static void write_le32(uint8_t *out, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) {
        out[i] = (uint8_t)(value >> (8 * i));
    }
}

static bool write_header(FILE *file, uint32_t data_bytes)
{
    uint8_t header[44] = {
        [0] = 'R', 'I', 'F', 'F',
        [8] = 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
        [16] = 16, [20] = 1, [22] = 1, [32] = 2, [34] = 16,
        [36] = 'd', 'a', 't', 'a',
    };
    write_le32(header + 4, data_bytes + 36);
    write_le32(header + 24, RATE);
    write_le32(header + 28, RATE * sizeof(int16_t));
    write_le32(header + 40, data_bytes);
    return fseek(file, 0, SEEK_SET) == 0 && fwrite(header, 1, sizeof(header), file) == sizeof(header);
}

static media_state_t capture(FILE *file, bool (*should_stop)(void))
{
    if (!write_header(file, 0)) {
        return MEDIA_WRITE_ERROR;
    }
    esp_err_t err = board_mic_open(RATE);
    if (err != ESP_OK) {
        ESP_LOGW("recorder", "Mic init: %s", esp_err_to_name(err));
        return MEDIA_MIC_ERROR;
    }
    pcm_start(RATE);
    int16_t samples[SAMPLES_PER_BLOCK];
    size_t total = 0;
    media_state_t status = MEDIA_READY;
    while (total < RATE * MAX_SECONDS && !should_stop()) {
        err = board_mic_read(samples, SAMPLES_PER_BLOCK);
        if (err != ESP_OK) {
            ESP_LOGW("recorder", "Mic read: %s", esp_err_to_name(err));
            status = MEDIA_MIC_ERROR;
            break;
        }
        if (fwrite(samples, sizeof(*samples), SAMPLES_PER_BLOCK, file) != SAMPLES_PER_BLOCK) {
            status = MEDIA_WRITE_ERROR;
            break;
        }
        total += SAMPLES_PER_BLOCK;
        pcm_meter_samples(samples, SAMPLES_PER_BLOCK);
    }
    board_mic_close();
    if (status == MEDIA_READY && total) {
        return write_header(file, total * sizeof(*samples)) ? MEDIA_SAVED : MEDIA_WRITE_ERROR;
    }
    return status;
}

media_state_t recording_capture(unsigned last, bool (*should_stop)(void))
{
    if (mkdir(RECORDING_DIR, 0775) != 0 && errno != EEXIST) {
        return MEDIA_WRITE_ERROR;
    }
    for (unsigned offset = 0; offset < MAX_NUMBER; ++offset) {
        unsigned number = (last + offset) % MAX_NUMBER + 1;
        char path[RECORDING_PATH_SIZE];
        char temporary[RECORDING_PATH_SIZE];
        recording_path(path, number);
        struct stat existing;
        if (stat(path, &existing) == 0) {
            continue;
        }
        if (errno != ENOENT) {
            return MEDIA_WRITE_ERROR;
        }
        snprintf(temporary, sizeof(temporary), RECORDING_DIR "/REC%04u.TMP", number);
        int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL, 0664);
        if (fd < 0) {
            if (errno == EEXIST) {
                continue;
            }
            return MEDIA_WRITE_ERROR;
        }
        FILE *file = fdopen(fd, "wb");
        if (!file) {
            close(fd);
            unlink(temporary);
            return MEDIA_WRITE_ERROR;
        }
        media_state_t status = capture(file, should_stop);
        if (fclose(file) != 0) {
            status = MEDIA_WRITE_ERROR;
        }
        if (status == MEDIA_SAVED) {
            if (rename(temporary, path) == 0) {
                catalog_update(number, true);
                ESP_LOGI("recorder", "Saved %s", path);
                return MEDIA_SAVED;
            }
            status = MEDIA_WRITE_ERROR;
        }
        unlink(temporary);
        return status;
    }
    return MEDIA_RECORD_LIMIT;
}
