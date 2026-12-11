idf_component_register(SRCS "desktop_ui.c" "device_icon.c" "utility_ui.c" "system_ui.c" "clock_face.c" "calendar_ui.c" "weather_ui.c"
    "alarm_ui.c" "storage_ui.c"
    INCLUDE_DIRS "." PRIV_REQUIRES board media player lights ui_theme power_monitor esp_system system_settings
    network_service weather_service alarm_schedule)
