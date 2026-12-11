idf_component_register(SRCS "network_service.c" "setup_portal.c" "portal_dns.c" "time_sync.c" INCLUDE_DIRS "include"
    EMBED_TXTFILES "portal.html" "portal.js"
    PRIV_REQUIRES esp_wifi esp_event esp_netif esp_http_server esp_hw_support lwip nvs_flash freertos log
    esp_http_client mbedtls esp_timer)
