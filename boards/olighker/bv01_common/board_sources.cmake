set(BV01_COMMON "${CMAKE_CURRENT_LIST_DIR}")
set(BV01_SOURCES
    "${BV01_COMMON}/board_common.c"
    "${BV01_COMMON}/board_battery.c"
    "${BV01_COMMON}/board_media.c"
    "${BV01_COMMON}/board_rgb.c")
set(BV01_REQUIRES esp_adc esp_driver_gpio esp_driver_spi esp_driver_i2s esp_driver_sdspi fatfs esp_lcd esp_hw_support)
