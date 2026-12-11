#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint32_t rate;
    uint32_t remaining;
    uint16_t channels;
} wav_info_t;

/* Leaves the stream positioned at the first PCM frame on success. */
bool wav_read_header(FILE *file, wav_info_t *info);
