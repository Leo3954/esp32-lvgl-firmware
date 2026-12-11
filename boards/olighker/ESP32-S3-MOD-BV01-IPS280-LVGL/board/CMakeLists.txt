include("${CMAKE_CURRENT_LIST_DIR}/../../bv01_common/board_sources.cmake")
idf_component_register(SRCS "board.c" ${BV01_SOURCES} INCLUDE_DIRS "${BV01_COMMON}/include"
    PRIV_REQUIRES ${BV01_REQUIRES} esp_driver_ledc)
