# This component's Kconfig enables the glyph layout required by the embedded CBIN.
idf_component_register(
    SRCS "oled_ui.c" "oled_font.c" "oled_weather.c" "oled_weather_icons.c"
         "oled_lights.c" "oled_clock_face.c"
         "xiaozhi_fonts/cbin_font.c"
         "xiaozhi_fonts/font_noto_sans_basic_14_1.c"
         "xiaozhi_fonts/font_material_symbols_14_1.c"
    INCLUDE_DIRS "."
    PRIV_INCLUDE_DIRS "xiaozhi_fonts"
    EMBED_FILES "oled_thin.bin" "xiaozhi_fonts/font_noto_sans_common_14_1.bin"
    PRIV_REQUIRES board media alarm_schedule power_monitor system_settings network_service weather_service
                  esp_app_format esp_rom heap log)
