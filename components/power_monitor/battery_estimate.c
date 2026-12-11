#include "battery_estimate.h"

enum {
    EMPTY_MV = 3000, FULL_MV = 4120, FULL_MAX_MV = 4250, FULL_RELEASE_MV = 4080,
    EMPTY_SECONDS = 8, FULL_SECONDS = 12, COMPLETION_WINDOW_SECONDS = 90,
};

// Display curve for a 1S 4.20 V pack. Only EMPTY_MV is used for firmware shutdown.
static const struct { uint16_t mv; uint8_t percent; } curve[] = {
    {EMPTY_MV, 0}, {3300, 2}, {3450, 5}, {3600, 15}, {3700, 30}, {3800, 55},
    {3900, 73}, {4000, 87}, {4100, 96}, {4200, 99},
};

static unsigned count_if(unsigned current, bool condition)
{
    return condition ? (current < 60 ? current + 1 : current) : 0;
}

static uint8_t interpolate(unsigned mv)
{
    if (mv <= curve[0].mv) {
        return 1; // Zero is reserved for the sustained low endpoint.
    }
    for (unsigned i = 1; i < sizeof(curve) / sizeof(curve[0]); ++i) {
        if (mv <= curve[i].mv) {
            unsigned result = curve[i - 1].percent + (mv - curve[i - 1].mv) *
                (curve[i].percent - curve[i - 1].percent) / (curve[i].mv - curve[i - 1].mv);
            return result ? result : 1;
        }
    }
    return 99;
}

void battery_estimate_sample(battery_estimate_t *m, power_source_t source, bool valid, uint16_t mv)
{
    if (!valid) {
        m->empty_streak = 0;
        m->full_streak = 0;
        m->charging_streak = 0;
        m->completion_window = 0;
        m->voltage_streak = 0;
        if (++m->invalid_streak >= 3) {
            *m = (battery_estimate_t){0};
        }
        return;
    }
    m->invalid_streak = 0;
    m->voltage_streak = count_if(m->voltage_streak, source == POWER_BATTERY);
    m->charging_streak = count_if(m->charging_streak, source == POWER_CHARGING);
    if (source == POWER_CHARGING && m->charging_streak >= 5) {
        m->completion_window = COMPLETION_WINDOW_SECONDS;
    } else if (source == POWER_USB && m->completion_window) {
        --m->completion_window;
    } else if (source != POWER_USB) {
        m->completion_window = 0;
    }
    if (m->voltage_streak >= 2 || m->charging_streak >= 5) {
        m->present = true;
    }
    if (!m->present) {
        return;
    }

    if (!m->ready) {
        m->voltage_q8 = mv * 256;
        m->percent = interpolate(mv);
        m->ready = true;
    } else {
        m->voltage_q8 += (mv * 256 - m->voltage_q8) / 8;
    }
    unsigned filtered = (m->voltage_q8 + 128) / 256;
    m->empty_streak = count_if(m->empty_streak, source == POWER_BATTERY && mv <= EMPTY_MV);
    m->full_streak = count_if(m->full_streak, source == POWER_USB && m->completion_window &&
                             mv >= FULL_MV && mv <= FULL_MAX_MV && filtered >= FULL_MV);
    if (m->full_streak >= FULL_SECONDS) {
        m->full = true;
    } else if (filtered <= FULL_RELEASE_MV) {
        m->full = false;
    }
    if (m->empty_streak >= EMPTY_SECONDS) {
        m->percent = 0;
        m->step_seconds = 0;
        return;
    }
    if (m->full) {
        m->percent = 100;
        m->step_seconds = 0;
        return;
    }
    if (m->percent == 100) {
        m->percent = 99;
    }
    if (m->percent == 0 && source != POWER_BATTERY) m->percent = 1;

    unsigned target = interpolate(filtered);
    bool rise = source == POWER_CHARGING && target > m->percent;
    bool fall = source == POWER_BATTERY && target < m->percent;
    if (rise || fall) {
        unsigned gap = rise ? target - m->percent : m->percent - target;
        unsigned interval = gap >= 10 ? 1 : rise ? 3 : 5;
        if (++m->step_seconds >= interval) {
            m->percent = rise ? m->percent + 1 : m->percent - 1;
            m->step_seconds = 0;
        }
    } else {
        m->step_seconds = 0;
    }
}
