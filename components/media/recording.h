#pragma once

#include <stdbool.h>
#include <stdio.h>
#include "media.h"

#define RECORDING_DIR "/sd/REC"
#define RECORDING_PATH_SIZE sizeof(RECORDING_DIR "/REC0000.WAV")

void recording_path(char path[RECORDING_PATH_SIZE], unsigned number);
void recording_catalog_scan(void);
bool recording_delete(unsigned number);
media_state_t recording_capture(unsigned last, bool (*should_stop)(void));
