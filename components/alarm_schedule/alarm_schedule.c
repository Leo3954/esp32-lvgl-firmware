#include "alarm_schedule.h"
#include "system_settings.h"
#include "esp_log.h"
#include "nvs.h"
#include <string.h>

enum { STORAGE_VERSION = 1, SNOOZE_MS = 5 * 60 * 1000, RING_MS = 60 * 1000 };
static const char *TAG = "alarm_clock";

typedef struct {
    uint8_t version;
    alarm_config_t slots[ALARM_SLOTS];
    uint32_t last_day[ALARM_SLOTS];
} alarm_store_t;

static alarm_store_t store = { .version = STORAGE_VERSION };
static nvs_handle_t storage;
static bool storage_ready;
static uint32_t snooze_at[ALARM_SLOTS], ringing_at;
static uint8_t snoozed, ringing;

static bool valid_config(alarm_config_t config)
{
    return config.hour < 24 && config.minute < 60 && !(config.days & 0x80) &&
           config.enabled <= 1 && config.used <= 1;
}

static bool commit(const alarm_store_t *candidate)
{
    esp_err_t err = storage_ready ? nvs_set_blob(storage, "events", candidate, sizeof(*candidate)) : ESP_ERR_INVALID_STATE;
    if (err == ESP_OK) err = nvs_commit(storage);
    if (err != ESP_OK) ESP_LOGW(TAG, "Cannot save alarms: %s", esp_err_to_name(err));
    return err == ESP_OK;
}

void alarm_schedule_start(void)
{
    storage_ready = nvs_open("alarm_clock", NVS_READWRITE, &storage) == ESP_OK;
    alarm_store_t saved;
    size_t size = sizeof(saved);
    if (!storage_ready || nvs_get_blob(storage, "events", &saved, &size) != ESP_OK ||
        size != sizeof(saved) || saved.version != STORAGE_VERSION) return;
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
        if (!valid_config(saved.slots[i])) saved.slots[i] = (alarm_config_t){0};
    }
    store = saved;
}

const alarm_config_t *alarm_schedule_get(unsigned slot)
{
    return &store.slots[slot];
}

static uint32_t day_id(const struct tm *local)
{
    return ((uint32_t)local->tm_year << 9) | (uint32_t)local->tm_yday;
}

bool alarm_schedule_save(unsigned slot, alarm_config_t config)
{
    if (slot >= ALARM_SLOTS || !valid_config(config)) return false;
    alarm_store_t candidate = store;
    candidate.slots[slot] = config;
    if (memcmp(&candidate.slots[slot], &store.slots[slot], sizeof(config)) == 0) return true;
    candidate.last_day[slot] = 0;
    time_t now = time(NULL);
    struct tm local;
    if (system_clock_valid(now) && localtime_r(&now, &local) &&
        local.tm_hour == config.hour && local.tm_min == config.minute) {
        candidate.last_day[slot] = day_id(&local);
    }
    if (!commit(&candidate)) return false;
    store = candidate;
    snoozed &= ~(1U << slot);
    return true;
}

void alarm_schedule_update(time_t now, uint32_t tick)
{
    uint8_t due = 0;
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
        unsigned bit = 1U << i;
        if ((snoozed & bit) && tick - snooze_at[i] >= SNOOZE_MS) {
            due |= bit;
            snoozed &= ~bit;
        }
    }
    if (ringing && tick - ringing_at >= RING_MS) ringing = 0;

    struct tm local;
    if (system_clock_valid(now) && localtime_r(&now, &local)) {
        uint32_t today = day_id(&local);
        bool triggered = false;
        for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
            alarm_config_t *alarm = &store.slots[i];
            if (!alarm->used || !alarm->enabled || store.last_day[i] == today ||
                alarm->hour != local.tm_hour || alarm->minute != local.tm_min ||
                (alarm->days && !(alarm->days & (1U << local.tm_wday)))) continue;
            due |= 1U << i;
            store.last_day[i] = today;
            triggered = true;
            ESP_LOGI(TAG, "Alarm %u due at %02d:%02d", i + 1, local.tm_hour, local.tm_min);
            if (!alarm->days) alarm->enabled = false;
        }
        if (triggered) commit(&store);
    }
    if (due) {
        ringing |= due;
        ringing_at = tick;
    }
}

bool alarm_schedule_armed(void)
{
    for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
        if (store.slots[i].used && store.slots[i].enabled) return true;
    }
    return false;
}

uint8_t alarm_schedule_ringing(void)
{
    return ringing;
}

void alarm_schedule_dismiss(bool snooze, uint32_t tick)
{
    if (snooze) {
        snoozed |= ringing;
        for (unsigned i = 0; i < ALARM_SLOTS; ++i) {
            if (ringing & (1U << i)) snooze_at[i] = tick;
        }
    }
    ringing = 0;
}
