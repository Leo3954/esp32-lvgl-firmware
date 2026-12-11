idf_component_register(SRCS "music_font.c" INCLUDE_DIRS "." EMBED_FILES "music_han.bin"
    REQUIRES lvgl__lvgl PRIV_REQUIRES esp_rom heap log)
