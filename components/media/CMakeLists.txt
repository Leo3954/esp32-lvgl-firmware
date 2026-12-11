idf_component_register(SRCS "media.c" "wav.c" "mp3.c" "pcm_output.c" "recording.c" "photo.c" "alarm.c"
    INCLUDE_DIRS "include" PRIV_REQUIRES board freertos heap esp_hw_support)
