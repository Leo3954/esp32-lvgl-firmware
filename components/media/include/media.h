#pragma once

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MEDIA_SCANNING, MEDIA_CARD_ERROR, MEDIA_LIST_ERROR, MEDIA_READY,
    MEDIA_PLAYING, MEDIA_UNSUPPORTED, MEDIA_READ_ERROR, MEDIA_AUDIO_ERROR, MEDIA_OFFLINE,
    MEDIA_RECORDING, MEDIA_SAVED, MEDIA_MIC_ERROR, MEDIA_WRITE_ERROR, MEDIA_RECORD_LIMIT,
    MEDIA_PHOTO_LOADING, MEDIA_PHOTO_READY, MEDIA_PHOTO_TOO_LARGE, MEDIA_PHOTO_ERROR, MEDIA_PHOTO_MEMORY,
    MEDIA_DELETING, MEDIA_DELETED, MEDIA_DELETE_ERROR,
} media_state_t;

typedef enum {
    MEDIA_LOOP_LIST, MEDIA_REPEAT_ONE, MEDIA_SHUFFLE, MEDIA_PLAY_ONCE, MEDIA_PLAY_MODE_COUNT,
} media_play_mode_t;

typedef struct {
    uint8_t *pixels;
    uint16_t width, height, stride;
} media_photo_t;

void media_start(void);
media_state_t media_state(void);
size_t media_count(void);
const char *media_title(size_t index);
media_play_mode_t media_play_mode(void);
void media_cycle_play_mode(void);
unsigned media_track_revision(void);
size_t media_current_track(void);
unsigned media_audio_level(void);
unsigned media_audio_seconds(void);
unsigned media_volume(void);
void media_change_volume(int step);
void media_play(size_t index);
void media_stop(void);
void media_set_shutdown(bool requested);
bool media_shutdown_ready(void);
void media_request_alarm(void);
void media_set_wake_alarm(bool ringing);
void media_record(void);
void media_play_recording(unsigned number);
void media_delete_recording(unsigned number);
size_t media_recording_count(void);
unsigned media_recording_at(size_t index);
unsigned media_last_recording(void);
size_t media_photo_count(void);
const char *media_photo_title(size_t index);
void media_request_photo(size_t index);
/* A successful take transfers the pixel allocation to the caller. */
bool media_take_photo(media_photo_t *photo);
