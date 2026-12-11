#pragma once

#include <stddef.h>
#include <stdint.h>
#include "media.h"

enum { PCM_BLOCK_FRAMES = 512 };

void pcm_start(uint32_t rate);
void pcm_meter_samples(const int16_t *input, size_t frames);
void pcm_reset_meter(void);
media_state_t pcm_write_mono(const int16_t *input, size_t frames, unsigned channels);
media_state_t pcm_drain(void);
