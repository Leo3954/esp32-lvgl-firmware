#include "weather_ui.h"
#include "app_theme.h"
#include "network_service.h"
#include "system_settings.h"
#include "weather_service.h"
#include <stdio.h>

enum { CITY_ROWS = 5 };
typedef enum { SKY_SUN, SKY_PARTLY, SKY_CLOUD, SKY_RAIN, SKY_SNOW, SKY_STORM, SKY_FOG, SKY_UNKNOWN } sky_t;
typedef struct {
    lv_obj_t *obj;
    sky_t sky;
    int size;
} weather_icon_t;
static lv_obj_t *screen, *title, *city_label, *hero, *temperature, *degrees, *condition, *update_status;
static lv_obj_t *rows[WEATHER_DAYS], *date_labels[WEATHER_DAYS], *range_labels[WEATHER_DAYS], *rain_labels[WEATHER_DAYS];
static weather_icon_t icons[WEATHER_DAYS + 1];
static lv_obj_t *attribution, *hint, *city_rows[CITY_ROWS];
static unsigned city, choice, last_revision;
static bool choosing_city, last_online, last_clock_valid, save_failed;

static sky_t sky_for(int code)
{
    if (code == 0) return SKY_SUN;
    if (code <= 2) return SKY_PARTLY;
    if (code == 3) return SKY_CLOUD;
    if (code == 45 || code == 48) return SKY_FOG;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SKY_SNOW;
    if (code >= 95) return SKY_STORM;
    return code >= 51 ? SKY_RAIN : SKY_UNKNOWN;
}

static uint32_t sky_color(sky_t sky)
{
    static const uint32_t colors[] = {0xffd183, 0xffd183, 0xcdddf2, 0x78ceff, 0xd7f8ff, 0xe2baff, 0xbbd7d3, 0xb3c5de};
    return colors[sky];
}

static void glyph_fill(lv_layer_t *layer, const lv_area_t *area, int size,
                       int x, int y, int w, int h, uint32_t color)
{
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color = lv_color_hex(color);
    rect.radius = LV_RADIUS_CIRCLE;
    const lv_area_t box = {area->x1 + x * size / 32, area->y1 + y * size / 32,
                           area->x1 + (x + w) * size / 32 - 1, area->y1 + (y + h) * size / 32 - 1};
    lv_draw_rect(layer, &rect, &box);
}

static void glyph_line(lv_layer_t *layer, const lv_area_t *area, int size,
                       int x1, int y1, int x2, int y2, uint32_t color)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = lv_color_hex(color);
    line.width = size >= 36 ? 3 : 2;
    line.round_start = line.round_end = true;
    line.p1 = (lv_point_precise_t){area->x1 + x1 * size / 32, area->y1 + y1 * size / 32};
    line.p2 = (lv_point_precise_t){area->x1 + x2 * size / 32, area->y1 + y2 * size / 32};
    lv_draw_line(layer, &line);
}

static void draw_icon(lv_event_t *event)
{
    weather_icon_t *icon = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(icon->obj, &area);
    int size = icon->size;
    sky_t sky = icon->sky;
    uint32_t accent = sky_color(sky);
    if (sky == SKY_SUN || sky == SKY_PARTLY) {
        int x = sky == SKY_SUN ? 16 : 11;
        int y = sky == SKY_SUN ? 16 : 11;
        glyph_fill(layer, &area, size, x - 6, y - 6, 12, 12, accent);
        static const int rays[][4] = {{0,-8,0,-11},{0,8,0,11},{-8,0,-11,0},{8,0,11,0},
                                       {-6,-6,-8,-8},{6,-6,8,-8},{-6,6,-8,8},{6,6,8,8}};
        for (unsigned i = 0; i < sizeof(rays) / sizeof(rays[0]); ++i) {
            glyph_line(layer, &area, size, x + rays[i][0], y + rays[i][1], x + rays[i][2], y + rays[i][3], accent);
        }
        if (sky == SKY_SUN) return;
    }
    if (sky == SKY_UNKNOWN) return;
    int offset = sky == SKY_PARTLY ? 4 : 0;
    uint32_t cloud = sky == SKY_STORM ? 0xb9a9d8 : 0xdceeff;
    glyph_fill(layer, &area, size, 3 + offset, 13, 24, 8, cloud);
    glyph_fill(layer, &area, size, 7 + offset, 9, 9, 10, cloud);
    glyph_fill(layer, &area, size, 13 + offset, 6, 11, 14, cloud);
    if (sky == SKY_RAIN) {
        for (int x = 9; x <= 23; x += 7) glyph_line(layer, &area, size, x, 24, x - 2, 29, accent);
    } else if (sky == SKY_SNOW) {
        for (int x = 9; x <= 23; x += 7) glyph_fill(layer, &area, size, x - 1, 25, 4, 4, accent);
    } else if (sky == SKY_STORM) {
        glyph_line(layer, &area, size, 18, 21, 13, 26, 0xffd183);
        glyph_line(layer, &area, size, 13, 26, 20, 26, 0xffd183);
        glyph_line(layer, &area, size, 20, 26, 15, 31, 0xffd183);
    } else if (sky == SKY_FOG) {
        glyph_line(layer, &area, size, 5, 24, 25, 24, accent);
        glyph_line(layer, &area, size, 9, 29, 21, 29, accent);
    }
}

static lv_obj_t *card(lv_obj_t *parent, int width, int height, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_bg_color(obj, lv_color_hex(APP_SURFACE), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    return obj;
}

static lv_obj_t *make_icon(lv_obj_t *parent, unsigned index, int size)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(obj, size, size);
    icons[index] = (weather_icon_t){.obj = obj, .size = size, .sky = SKY_UNKNOWN};
    lv_obj_add_event_cb(obj, draw_icon, LV_EVENT_DRAW_MAIN, &icons[index]);
    return obj;
}

static void show_icon(unsigned index, sky_t sky)
{
    if (icons[index].sky != sky) {
        icons[index].sky = sky;
        lv_obj_invalidate(icons[index].obj);
    }
}

static bool weather_connected(bool online, bool clock_valid)
{
#if CONFIG_MBEDTLS_HAVE_TIME_DATE
    return online && clock_valid;
#else
    (void)clock_valid;
    return online;
#endif
}

static const char *description(int code)
{
    if (code == 0) return "Clear";
    if (code == 1 || code == 2) return "Partly cloudy";
    if (code == 3) return "Overcast";
    if (code == 45 || code == 48) return "Fog";
    if (code >= 51 && code <= 57) return "Drizzle";
    if (code >= 61 && code <= 67) return "Rain";
    if (code >= 71 && code <= 77) return "Snow";
    if (code >= 80 && code <= 82) return "Showers";
    if (code == 85 || code == 86) return "Snow showers";
    if (code >= 95) return "Thunder";
    return "Unknown";
}

static void refresh(void)
{
    bool online = network_status().state == NET_ONLINE;
    bool valid = system_clock_valid(time(NULL));
    weather_forecast_t forecast = weather_forecast(city);
    last_online = online;
    last_clock_valid = valid;
    last_revision = forecast.revision;

    lv_obj_set_flag(hero, LV_OBJ_FLAG_HIDDEN, choosing_city);
    lv_obj_set_flag(attribution, LV_OBJ_FLAG_HIDDEN, choosing_city);
    for (unsigned i = 0; i < WEATHER_DAYS; ++i) lv_obj_set_flag(rows[i], LV_OBJ_FLAG_HIDDEN, choosing_city || !forecast.has_data);
    for (unsigned i = 0; i < CITY_ROWS; ++i) lv_obj_set_flag(city_rows[i], LV_OBJ_FLAG_HIDDEN, !choosing_city);

    if (choosing_city) {
        lv_label_set_text_fmt(city_label, "%u/%u", choice + 1, weather_city_count());
        unsigned first = choice / CITY_ROWS * CITY_ROWS;
        for (unsigned i = 0; i < CITY_ROWS; ++i) {
            unsigned index = first + i;
            lv_label_set_text(city_rows[i], weather_city_name(index));
            lv_obj_set_style_bg_opa(city_rows[i], index == choice ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        }
        lv_label_set_text(hint, save_failed ? "Save failed. BOOT: Retry" : "VOL+/-: City    BOOT: Save");
        return;
    }
    lv_label_set_text(city_label, weather_city_name(city));
    sky_t sky = forecast.has_data ? sky_for(forecast.code) : SKY_UNKNOWN;
    show_icon(0, sky);
    lv_color_t accent = lv_color_hex(sky_color(sky));
    lv_obj_set_style_border_color(hero, accent, 0);
    lv_obj_set_style_text_color(condition, accent, 0);
    if (forecast.has_data) {
        lv_label_set_text_fmt(temperature, "%d", forecast.temperature);
        lv_label_set_text(condition, description(forecast.code));
        for (unsigned i = 0; i < WEATHER_DAYS; ++i) {
            weather_day_t *day = &forecast.days[i];
            sky_t daily_sky = sky_for(day->code);
            show_icon(i + 1, daily_sky);
            lv_obj_set_style_text_color(date_labels[i], lv_color_hex(sky_color(daily_sky)), 0);
            lv_label_set_text(date_labels[i], day->date + 5);
            if (day->rain >= 0) lv_label_set_text_fmt(rain_labels[i], "%d%%", day->rain);
            else lv_label_set_text(rain_labels[i], "--");
            lv_label_set_text_fmt(range_labels[i], "%d / %d°C", day->low, day->high);
        }
    } else {
        lv_label_set_text(temperature, "--");
        lv_label_set_text(condition, "Forecast");
    }
    lv_obj_align_to(degrees, temperature, LV_ALIGN_OUT_RIGHT_MID, 3, 0);
    if (!online) lv_label_set_text(update_status, forecast.has_data ? "Offline / cached" : "Connect Wi-Fi");
    else if (!weather_connected(online, valid)) lv_label_set_text(update_status, "Syncing clock");
    else if (forecast.busy) lv_label_set_text(update_status, "Updating...");
    else if (forecast.failed) lv_label_set_text(update_status, forecast.has_data ? "Cached data" : "Retrying...");
    else lv_label_set_text(update_status, forecast.has_data ? "" : "Waiting for data");
    lv_label_set_text(hint, "VOL+: City   VOL-: Refresh");
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    bool online = network_status().state == NET_ONLINE;
    bool valid = system_clock_valid(time(NULL));
    if (weather_connected(online, valid)) {
        unsigned saved = system_setting_get(SETTING_WEATHER_CITY);
        weather_request(saved < weather_city_count() ? saved : 0, false);
    }
    if (!screen || lv_screen_active() != screen || choosing_city) return;
    if (last_online != online || last_clock_valid != valid || last_revision != weather_forecast(city).revision) refresh();
}

void weather_ui_button(board_button_t button)
{
    if (choosing_city) {
        save_failed = false;
        if (button == BOARD_BUTTON_SELECT) {
            if (system_setting_set(SETTING_WEATHER_CITY, choice)) {
                city = choice;
                choosing_city = false;
            } else {
                save_failed = true;
            }
        } else {
            unsigned count = weather_city_count();
            choice = button == BOARD_BUTTON_PREVIOUS ? (choice + count - 1) % count : (choice + 1) % count;
        }
    } else if (button == BOARD_BUTTON_PREVIOUS) {
        choice = city;
        choosing_city = true;
    } else if (button == BOARD_BUTTON_NEXT &&
               weather_connected(network_status().state == NET_ONLINE, system_clock_valid(time(NULL)))) {
        weather_request(city, true);
    }
    refresh();
}

static void create_screen(void)
{
    screen = lv_obj_create(NULL);
    title = app_theme_label(screen, "", false);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 14, 12);
    city_label = app_theme_label(screen, "", true);
    lv_obj_align(city_label, LV_ALIGN_TOP_RIGHT, -14, 12);
    hero = card(screen, 292, 73, 13);
    lv_obj_align(hero, LV_ALIGN_TOP_LEFT, 14, 37);
    lv_obj_set_style_border_width(hero, 1, 0);
    lv_obj_set_style_bg_grad_color(hero, lv_color_hex(0x233c5c), 0);
    lv_obj_set_style_bg_grad_dir(hero, LV_GRAD_DIR_HOR, 0);
    temperature = app_theme_label(hero, "", false);
    lv_obj_set_style_text_font(temperature, &lv_font_montserrat_48, 0);
    lv_obj_align(temperature, LV_ALIGN_LEFT_MID, 10, 0);
    degrees = app_theme_label(hero, "°C", true);
    condition = app_theme_label(hero, "", false);
    lv_obj_align(condition, LV_ALIGN_TOP_LEFT, 125, 16);
    update_status = app_theme_label(hero, "", true);
    lv_obj_set_style_text_font(update_status, LV_FONT_DEFAULT, 0);
    lv_obj_set_width(update_status, 108);
    lv_label_set_long_mode(update_status, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_align(update_status, LV_ALIGN_TOP_LEFT, 125, 42);
    lv_obj_align(make_icon(hero, 0, 42), LV_ALIGN_RIGHT_MID, -10, 0);
    for (unsigned i = 0; i < WEATHER_DAYS; ++i) {
        rows[i] = card(screen, 94, 69, 9);
        lv_obj_align(rows[i], LV_ALIGN_TOP_LEFT, 14 + 99 * i, 117);
        date_labels[i] = app_theme_label(rows[i], "", false);
        lv_obj_set_style_text_font(date_labels[i], LV_FONT_DEFAULT, 0);
        lv_obj_align(date_labels[i], LV_ALIGN_TOP_MID, 0, 4);
        lv_obj_align(make_icon(rows[i], i + 1, 24), LV_ALIGN_TOP_LEFT, 12, 21);
        rain_labels[i] = app_theme_label(rows[i], "", true);
        lv_obj_set_style_text_font(rain_labels[i], LV_FONT_DEFAULT, 0);
        lv_obj_align(rain_labels[i], LV_ALIGN_TOP_RIGHT, -11, 25);
        range_labels[i] = app_theme_label(rows[i], "", false);
        lv_obj_set_style_text_font(range_labels[i], LV_FONT_DEFAULT, 0);
        lv_obj_align(range_labels[i], LV_ALIGN_BOTTOM_MID, 0, -5);
    }
    attribution = app_theme_label(screen, "Open-Meteo  |  Rain %", true);
    lv_obj_set_style_text_font(attribution, LV_FONT_DEFAULT, 0);
    lv_obj_align(attribution, LV_ALIGN_BOTTOM_MID, 0, -35);
    for (unsigned i = 0; i < CITY_ROWS; ++i) {
        city_rows[i] = app_theme_label(screen, "", false);
        lv_obj_set_size(city_rows[i], 292, 26);
        lv_obj_set_style_radius(city_rows[i], 5, 0);
        lv_obj_set_style_bg_color(city_rows[i], lv_color_hex(APP_FOCUS), 0);
        lv_obj_set_style_pad_left(city_rows[i], 10, 0);
        lv_obj_set_style_pad_top(city_rows[i], 3, 0);
        lv_obj_align(city_rows[i], LV_ALIGN_TOP_LEFT, 14, 43 + 29 * i);
    }
    hint = app_theme_toolbar(screen, "");
}

void weather_ui_start(void)
{
    lv_timer_create(tick, 750, NULL);
}

void weather_ui_open(void)
{
    if (!screen) create_screen();
    city = system_setting_get(SETTING_WEATHER_CITY);
    if (city >= weather_city_count()) city = 0;
    choosing_city = false;
    save_failed = false;
    app_theme_screen(screen);
    app_theme_localize(title, "Weather", "天气");
    if (weather_connected(network_status().state == NET_ONLINE, system_clock_valid(time(NULL)))) weather_request(city, false);
    refresh();
    lv_screen_load(screen);
}
