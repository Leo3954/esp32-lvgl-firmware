cmake_minimum_required(VERSION 3.22)
set(IDF_TARGET esp32s3)
set(IPS280_BOARD "ESP32-S3-MOD-BV01-IPS280-LVGL")
set(OLED242_BOARD "ESP32-S3-MOD-BV01-OLED242-LVGL")
set(FIRMWARE_BOARD "${IPS280_BOARD}" CACHE STRING "Board profile")
if(FIRMWARE_BOARD STREQUAL "olighker_esp32s3_lcd28")
    # Migrate the former board name in existing local build caches.
    set(FIRMWARE_BOARD "${IPS280_BOARD}" CACHE STRING "Board profile" FORCE)
elseif(NOT FIRMWARE_BOARD STREQUAL IPS280_BOARD AND NOT FIRMWARE_BOARD STREQUAL OLED242_BOARD)
    message(FATAL_ERROR "Unsupported board: ${FIRMWARE_BOARD}. Supported: ${IPS280_BOARD}, ${OLED242_BOARD}")
endif()
set_property(CACHE FIRMWARE_BOARD PROPERTY STRINGS "${IPS280_BOARD}" "${OLED242_BOARD}")
if(FIRMWARE_BOARD STREQUAL OLED242_BOARD)
    set(FIRMWARE_APPS "${CMAKE_CURRENT_LIST_DIR}/apps/oled/desktop")
else()
    set(FIRMWARE_APPS
        "${CMAKE_CURRENT_LIST_DIR}/apps/player"
        "${CMAKE_CURRENT_LIST_DIR}/apps/desktop"
        "${CMAKE_CURRENT_LIST_DIR}/apps/lights")
endif()
set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/boards/olighker/${FIRMWARE_BOARD}/board"
    ${FIRMWARE_APPS})
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(${FIRMWARE_BOARD})
