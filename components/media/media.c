#include "media.h"
#include "alarm.h"
#include "board_media.h"
#include "mp3.h"
#include "pcm_output.h"
#include "photo.h"
#include "recording.h"
#include "wav.h"
#include <dirent.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define MOUNT_PATH "/sd"
enum { MAX_TRACKS = 64, MAX_PHOTOS = 64, NAME_BYTES = 256 };

static const char *TAG = "media";
static char tracks[MAX_TRACKS][NAME_BYTES];
static char photos[MAX_PHOTOS][NAME_BYTES];
static atomic_uint track_count;
static atomic_uint photo_count;
static atomic_uint current_track;
static atomic_uint track_revision;
static atomic_int play_mode = MEDIA_LOOP_LIST;
static atomic_int state = MEDIA_SCANNING;
static atomic_bool stop_requested;
static atomic_bool alarm_pending;
static atomic_bool wake_alarm;
static atomic_bool shutdown_requested, shutdown_ready;
static QueueHandle_t commands;
static QueueHandle_t photo_results;

typedef enum { PLAY_TRACK, RECORD, PLAY_RECORDING, DELETE_RECORDING, SHOW_PHOTO, WAKE_FOR_ALARM } command_type_t;
typedef struct {
    command_type_t type;
    size_t index;
} media_command_t;

static int compare_titles(const void *a, const void *b)
{
    return strcasecmp(a, b);
}

static bool is_mp3(const char *name, size_t len)
{
    return len > 4 && strcasecmp(name + len - 4, ".mp3") == 0;
}

static bool is_jpeg(const char *name, size_t len)
{
    return (len > 4 && strcasecmp(name + len - 4, ".jpg") == 0) ||
           (len > 5 && strcasecmp(name + len - 5, ".jpeg") == 0);
}

static bool scan_card(void)
{
    DIR *dir = opendir(MOUNT_PATH);
    if (!dir) {
        return false;
    }
    unsigned count = 0;
    unsigned images = 0;
    struct dirent *entry;
    errno = 0;
    while ((count < MAX_TRACKS || images < MAX_PHOTOS) && (entry = readdir(dir))) {
        const char *name = entry->d_name;
        size_t len = strlen(name);
        if (entry->d_type != DT_REG || name[0] == '.' || len <= 4 || len >= NAME_BYTES) {
            continue;
        }
        if (count < MAX_TRACKS && (is_mp3(name, len) || strcasecmp(name + len - 4, ".wav") == 0)) {
            memcpy(tracks[count++], name, len + 1);
        } else if (images < MAX_PHOTOS && is_jpeg(name, len)) {
            memcpy(photos[images++], name, len + 1);
        }
    }
    int read_error = errno;
    closedir(dir);
    if (read_error != 0) {
        return false;
    }
    qsort(tracks, count, sizeof(tracks[0]), compare_titles);
    qsort(photos, images, sizeof(photos[0]), compare_titles);
    atomic_store(&track_count, count);
    atomic_store(&photo_count, images);
    return true;
}

static bool should_stop(void)
{
    return atomic_load(&stop_requested) || atomic_load(&shutdown_requested);
}

static bool should_stop_playback(void)
{
    return should_stop() || atomic_load(&alarm_pending) || atomic_load(&wake_alarm);
}

static bool wake_alarm_active(void)
{
    return atomic_load(&wake_alarm) && !atomic_load(&shutdown_requested);
}

static bool should_stop_recording(void)
{
    return should_stop() || wake_alarm_active();
}

static media_state_t stream_pcm(FILE *file, wav_info_t wav)
{
    int16_t input[PCM_BLOCK_FRAMES * 2];
    const size_t frame_bytes = wav.channels * sizeof(int16_t);
    while (wav.remaining && !should_stop_playback()) {
        size_t frames = wav.remaining / frame_bytes;
        if (frames > PCM_BLOCK_FRAMES) {
            frames = PCM_BLOCK_FRAMES;
        }
        if (fread(input, frame_bytes, frames, file) != frames) {
            return MEDIA_READ_ERROR;
        }
        media_state_t result = pcm_write_mono(input, frames, wav.channels);
        if (result != MEDIA_READY) {
            return result;
        }
        wav.remaining -= frames * frame_bytes;
    }
    return should_stop_playback() ? MEDIA_READY : pcm_drain();
}

static media_state_t play_wav(FILE *file)
{
    wav_info_t wav;
    media_state_t result = MEDIA_UNSUPPORTED;
    if (wav_read_header(file, &wav)) {
        esp_err_t err = board_audio_open(wav.rate);
        if (err == ESP_OK) {
            pcm_start(wav.rate);
            ESP_LOGI(TAG, "WAV: %lu Hz, %u channels", (unsigned long)wav.rate, wav.channels);
            result = stream_pcm(file, wav);
            board_audio_close();
        } else {
            ESP_LOGW(TAG, "I2S setup failed: %s", esp_err_to_name(err));
            result = MEDIA_AUDIO_ERROR;
        }
    }
    return result;
}

static media_state_t play_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        return MEDIA_READ_ERROR;
    }
    ESP_LOGI(TAG, "Playing %s", path);
    media_state_t result = is_mp3(path, strlen(path)) ? mp3_play(file, should_stop_playback) : play_wav(file);
    fclose(file);
    return result;
}

static media_state_t play_music(size_t index)
{
    const size_t count = media_count();
    char path[sizeof(MOUNT_PATH) + NAME_BYTES + 1];
    while (!should_stop_playback()) {
        atomic_store(&current_track, index);
        atomic_fetch_add(&track_revision, 1);
        snprintf(path, sizeof(path), MOUNT_PATH "/%s", tracks[index]);
        media_state_t result = play_file(path);
        if (result != MEDIA_READY || should_stop_playback()) return result;
        switch (media_play_mode()) {
        case MEDIA_LOOP_LIST: index = (index + 1) % count; break;
        case MEDIA_REPEAT_ONE: break;
        case MEDIA_SHUFFLE:
            if (count > 1) index = (index + 1 + esp_random() % (count - 1)) % count;
            break;
        case MEDIA_PLAY_ONCE:
        default: return MEDIA_READY;
        }
    }
    return MEDIA_READY;
}

static media_state_t handle_command(media_command_t command)
{
    if (command.type == RECORD) {
        return recording_capture(media_last_recording(), should_stop_recording);
    }
    if (command.type == PLAY_RECORDING) {
        char path[RECORDING_PATH_SIZE];
        recording_path(path, command.index);
        return play_file(path);
    }
    if (command.type == DELETE_RECORDING) return recording_delete(command.index) ? MEDIA_DELETED : MEDIA_DELETE_ERROR;
    if (command.type == PLAY_TRACK) return play_music(command.index);
    char path[sizeof(MOUNT_PATH) + NAME_BYTES + 1];
    if (command.type == SHOW_PHOTO) {
        snprintf(path, sizeof(path), MOUNT_PATH "/%s", photos[command.index]);
        media_photo_t photo;
        media_state_t result = photo_read(path, &photo);
        if (result == MEDIA_PHOTO_READY && xQueueSend(photo_results, &photo, 0) != pdTRUE) {
            free(photo.pixels);
            return MEDIA_PHOTO_ERROR;
        }
        return result;
    }
    return MEDIA_READY;
}

static void media_task(void *context)
{
    (void)context;
    esp_err_t err = board_storage_mount(MOUNT_PATH);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "TF mount failed: %s", esp_err_to_name(err));
        atomic_store(&state, MEDIA_CARD_ERROR);
    } else if (!scan_card()) {
        atomic_store(&state, MEDIA_LIST_ERROR);
    } else {
        recording_catalog_scan();
        atomic_store(&state, MEDIA_READY);
    }
    for (;;) {
        if (atomic_load(&shutdown_requested)) {
            atomic_store(&shutdown_ready, true);
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        atomic_store(&shutdown_ready, false);
        if (wake_alarm_active()) {
            esp_err_t err = alarm_play(wake_alarm_active);
            if (err != ESP_OK) ESP_LOGW(TAG, "Wake alarm audio: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(650));
            continue;
        }
        if (atomic_exchange(&alarm_pending, false)) {
            esp_err_t alarm_error = alarm_play(NULL);
            if (alarm_error != ESP_OK) {
                ESP_LOGW(TAG, "Timer audio: %s", esp_err_to_name(alarm_error));
            }
        }
        media_command_t command;
        if (xQueueReceive(commands, &command, portMAX_DELAY) == pdTRUE && command.type != WAKE_FOR_ALARM) {
            if (atomic_load(&shutdown_requested)) {
                atomic_store(&state, MEDIA_READY);
                continue;
            }
            atomic_store(&state, handle_command(command));
        }
    }
}

void media_start(void)
{
    commands = xQueueCreate(2, sizeof(media_command_t));
    photo_results = xQueueCreate(1, sizeof(media_photo_t));
    if (!commands || !photo_results || xTaskCreate(media_task, "media", 12288, NULL, 4, NULL) != pdPASS) {
        if (commands) {
            vQueueDelete(commands);
            commands = NULL;
        }
        if (photo_results) {
            vQueueDelete(photo_results);
            photo_results = NULL;
        }
        atomic_store(&state, MEDIA_OFFLINE);
    }
}

media_state_t media_state(void)
{
    return atomic_load(&state);
}

size_t media_count(void)
{
    return atomic_load(&track_count);
}

const char *media_title(size_t index)
{
    return index < media_count() ? tracks[index] : "";
}

media_play_mode_t media_play_mode(void)
{
    return atomic_load(&play_mode);
}

void media_cycle_play_mode(void)
{
    atomic_store(&play_mode, (media_play_mode() + 1) % MEDIA_PLAY_MODE_COUNT);
}

unsigned media_track_revision(void)
{
    return atomic_load(&track_revision);
}

size_t media_current_track(void)
{
    return atomic_load(&current_track);
}

static void submit(media_command_t command)
{
    media_state_t current = media_state();
    if (atomic_load(&shutdown_requested) ||
        current == MEDIA_SCANNING || current == MEDIA_PLAYING || current == MEDIA_RECORDING || current == MEDIA_DELETING ||
        current == MEDIA_PHOTO_LOADING ||
        current == MEDIA_CARD_ERROR || current == MEDIA_LIST_ERROR || current == MEDIA_OFFLINE) {
        return;
    }
    atomic_store(&stop_requested, false);
    if (command.type != SHOW_PHOTO) pcm_reset_meter();
    atomic_store(&state, command.type == SHOW_PHOTO ? MEDIA_PHOTO_LOADING :
                         command.type == RECORD ? MEDIA_RECORDING :
                         command.type == DELETE_RECORDING ? MEDIA_DELETING : MEDIA_PLAYING);
    if (xQueueSend(commands, &command, 0) != pdTRUE) {
        atomic_store(&state, MEDIA_AUDIO_ERROR);
    }
}

void media_play(size_t index)
{
    if (index < media_count()) {
        submit((media_command_t){ .type = PLAY_TRACK, .index = index });
    }
}

void media_record(void)
{
    submit((media_command_t){ .type = RECORD });
}

void media_play_recording(unsigned number)
{
    if (number && number <= 9999) submit((media_command_t){ .type = PLAY_RECORDING, .index = number });
}

void media_delete_recording(unsigned number)
{
    if (number && number <= 9999) submit((media_command_t){ .type = DELETE_RECORDING, .index = number });
}

unsigned media_last_recording(void)
{
    return media_recording_at(0);
}

size_t media_photo_count(void)
{
    return atomic_load(&photo_count);
}

const char *media_photo_title(size_t index)
{
    return index < media_photo_count() ? photos[index] : "";
}

void media_request_photo(size_t index)
{
    if (index < media_photo_count()) {
        submit((media_command_t){ .type = SHOW_PHOTO, .index = index });
    }
}

bool media_take_photo(media_photo_t *photo)
{
    return photo_results && xQueueReceive(photo_results, photo, 0) == pdTRUE;
}

void media_stop(void)
{
    atomic_store(&stop_requested, true);
}

void media_set_shutdown(bool requested)
{
    atomic_store(&shutdown_ready, false);
    atomic_store(&shutdown_requested, requested);
    if (requested && commands) {
        const media_command_t wake = { .type = WAKE_FOR_ALARM };
        xQueueSend(commands, &wake, 0);
    }
}

bool media_shutdown_ready(void)
{
    return !commands || atomic_load(&shutdown_ready);
}

void media_request_alarm(void)
{
    if (commands && !atomic_exchange(&alarm_pending, true)) {
        const media_command_t wake = { .type = WAKE_FOR_ALARM };
        xQueueSend(commands, &wake, 0);
    }
}

void media_set_wake_alarm(bool ringing)
{
    bool previous = atomic_exchange(&wake_alarm, ringing);
    if (ringing && !previous && commands) {
        const media_command_t wake = { .type = WAKE_FOR_ALARM };
        xQueueSend(commands, &wake, 0);
    }
}
