idf_component_register(SRCS "power_monitor.c" "battery_estimate.c" INCLUDE_DIRS "include"
    PRIV_REQUIRES board freertos log)
