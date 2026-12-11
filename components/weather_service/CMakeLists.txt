idf_component_register(SRCS "weather_service.c" INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_http_client mbedtls esp_timer)

set(WEATHER_FORECAST_URL "https://api.open-meteo.com/v1/forecast" CACHE STRING
    "HTTPS forecast endpoint with Open-Meteo response format")
target_compile_definitions(${COMPONENT_LIB} PRIVATE WEATHER_FORECAST_URL="${WEATHER_FORECAST_URL}")
