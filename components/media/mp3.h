#pragma once

#include <stdbool.h>
#include <stdio.h>
#include "media.h"

media_state_t mp3_play(FILE *file, bool (*should_stop)(void));
