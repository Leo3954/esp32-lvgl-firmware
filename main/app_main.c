#include "board.h"
#include "desktop_ui.h"
#include "media.h"
#include "network_service.h"
#include "power_monitor.h"
#include "system_settings.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lvgl_port.h"

static const char *TAG = "desktop_boot";

static void extend_lvgl_heap(void)
{
#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN
    // The built-in TLSF allocator limits each pool to its configured block range.
    // Add one pool the size of the original arena without consuming internal RAM.
    void *pool = heap_caps_malloc(LV_MEM_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pool && lv_mem_add_pool(pool, LV_MEM_SIZE)) return;
    heap_caps_free(pool);
    ESP_LOGW(TAG, "LVGL PSRAM pool unavailable");
#endif
}

void app_main(void)
{
    ESP_ERROR_CHECK(board_start());
    system_settings_start();
    media_start();
    power_monitor_start();
    network_service_start();
    ESP_ERROR_CHECK(lvgl_port_lock(0) ? ESP_OK : ESP_ERR_TIMEOUT);
    extend_lvgl_heap();
    desktop_ui_start();
    lv_mem_monitor_t memory;
    lv_mem_monitor(&memory);
    if (board_set_backlight_percent(system_brightness()) != ESP_OK) {
        ESP_ERROR_CHECK(board_enable_backlight());
    }
    lvgl_port_unlock();
    ESP_LOGI(TAG, "Desktop ready, LVGL heap free: %zu of %zu bytes", memory.free_size, memory.total_size);
}
