#include <time.h>

#include "esp_check.h"
#include "esp_log.h"

#include "cmnd.h"
#include "display.h"
#include "esp_lv_adapter.h"
#include "lv_demos.h" // IWYU pragma: keep
#include "lvgl.h"
#include "lvgl_adapter.h"
#if CONFIG_ENABLE_SUPERVISOR_NETWORK
#include "network_adapter.h"
#endif
#include "ui.h"
#ifndef CONFIG_TOUCH_NONE
#include "touch.h"
#endif
#if CONFIG_ENABLE_SUPERVISOR_WEATHER
#include "weather_adapter.h"
#endif

#define TAG "cikon:adapter:lvgl"

// A clock before this has not been set yet
#define LVGL_ADAPTER_TIME_VALID 1600000000

static lv_display_t *lvgl_display = NULL;
static bool first_frame_done = false;
static const ui_subjects_t *lvgl_adapter_subjects = NULL;
// The weather knows the offset of local time, no time zone is set on the device
static int32_t lvgl_adapter_utc_offset = 0;
// The update of the weather on the screen
static time_t lvgl_adapter_weather_shown = 0;

#if CONFIG_ENABLE_SUPERVISOR_WEATHER
static void lvgl_adapter_show_weather(void) {
    weather_t weather;
    if (!weather_adapter_get(&weather) || weather.updated == lvgl_adapter_weather_shown) {
        return;
    }
    lvgl_adapter_weather_shown = weather.updated;
    lvgl_adapter_utc_offset = weather.utc_offset;

    const ui_subjects_t *s = lvgl_adapter_subjects;
    lv_subject_set_string(s->weather_text, weather.text ? weather.text : "");
    // Both enums go from the mildest to the worst in the same order
    lv_subject_set_int(s->weather_kind, (int32_t)weather.kind);
    lv_subject_set_int(s->night, weather.night);
    lv_subject_set_int(s->temp, weather.temp);
    lv_subject_set_int(s->feels, weather.feels);
    lv_subject_set_int(s->wind, weather.wind_kmh);
    lv_subject_set_int(s->wind_dir, weather.wind_deg);
    lv_subject_set_int(s->humidity, weather.humidity);
    lv_subject_set_int(s->pressure, weather.pressure);
    lv_subject_set_int(s->rain, weather.rain_pct);
    lv_subject_set_int(s->rain_mm, weather.rain_mm10);
    lv_subject_set_int(s->sunrise, weather.sunrise);
    lv_subject_set_int(s->sunset, weather.sunset);
    lv_subject_set_int(s->aqi, weather.aqi);
    lv_subject_set_int(s->pm25, weather.pm25);
    for (int i = 0; i < UI_FORECAST_DAYS && i < WEATHER_DAYS; i++) {
        if (!weather.days[i].valid) {
            continue;
        }
        // Both enums go from the mildest to the worst in the same order
        lv_subject_set_int(s->forecast_kind[i], (int32_t)weather.days[i].kind);
        lv_subject_set_int(s->forecast_max[i], weather.days[i].max);
        lv_subject_set_int(s->forecast_min[i], weather.days[i].min);
    }
    lv_subject_set_int(s->weather_ready, 1);
}
#endif

static void lvgl_adapter_show_time(void) {
    time_t now = time(NULL);
    if (now < LVGL_ADAPTER_TIME_VALID) {
        return;
    }
    now += lvgl_adapter_utc_offset;
    struct tm local;
    gmtime_r(&now, &local);

    const ui_subjects_t *s = lvgl_adapter_subjects;
    lv_subject_set_int(s->hour, local.tm_hour);
    lv_subject_set_int(s->minute, local.tm_min);
    lv_subject_set_int(s->weekday, local.tm_wday);
    lv_subject_set_int(s->day, local.tm_mday);
    lv_subject_set_int(s->month, local.tm_mon + 1);
}

#if CONFIG_ENABLE_SUPERVISOR_NETWORK
static void lvgl_adapter_show_networks(void) {
    network_adapter_links_t links;
    network_adapter_get_links(&links);

    const ui_subjects_t *s = lvgl_adapter_subjects;
    int32_t net = 0;
    if (links.active_links & ACTIVE_LINK_WIFI) {
        net |= UI_NET_WIFI;
        lv_subject_set_int(s->wifi_rssi, links.wifi_rssi);
    }
    if (links.active_links & ACTIVE_LINK_ETHERNET) {
        net |= UI_NET_ETHERNET;
    }
    if (links.active_links & ACTIVE_LINK_THREAD) {
        net |= UI_NET_THREAD;
    }
    lv_subject_set_int(s->net, net);
}
#endif

// The screen pulls what it shows, in the LVGL task
static void lvgl_adapter_tick(lv_timer_t *timer) {
    (void)timer;
    if (lvgl_adapter_subjects == NULL) { // a demo is on instead of the screen
        return;
    }
#if CONFIG_ENABLE_SUPERVISOR_WEATHER
    lvgl_adapter_show_weather();
#endif
    lvgl_adapter_show_time();
#if CONFIG_ENABLE_SUPERVISOR_NETWORK
    lvgl_adapter_show_networks();
#endif
}

// Runs in the LVGL task
static void lvgl_adapter_start_screen(void *arg) {
    (void)arg;
#if CONFIG_LV_USE_DEMO_BENCHMARK // turns the widgets demo on too, so it is checked first
    lv_demo_benchmark();
#elif CONFIG_LV_USE_DEMO_MUSIC
    lv_demo_music();
#elif CONFIG_LV_USE_DEMO_STRESS
    lv_demo_stress();
#elif CONFIG_LV_USE_DEMO_WIDGETS
    lv_demo_widgets();
#else
    lvgl_adapter_subjects = ui_create();
#endif
    lvgl_adapter_tick(lv_timer_create(lvgl_adapter_tick, 1000, NULL));
}

// The backlight goes on once there is a frame, so the screen does not light up with nothing on it
static void lvgl_adapter_on_first_frame(lv_event_t *event) {
    (void)event;
    if (first_frame_done) {
        return;
    }
    first_frame_done = true;

    const char *backlight = display_get_info()->backlight;
    if (backlight) {
        cmnd_submit(backlight, "{\"on\":true}");
    }
}

// The screen works without touch, so a failure is only logged
static void lvgl_adapter_init_touch(const display_info_t *info) {
#ifndef CONFIG_TOUCH_NONE
    if (touch_init(info->width, info->height) != ESP_OK) {
        ESP_LOGE(TAG, "Touch init failed");
        return;
    }

    esp_lv_adapter_touch_config_t touch_config =
        ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(lvgl_display, touch_get_handle());
    if (!esp_lv_adapter_register_touch(&touch_config)) {
        ESP_LOGE(TAG, "Touch registration failed");
        touch_shutdown();
    }
#else
    (void)info;
#endif
}

static esp_err_t lvgl_adapter_init(void) {
    if (lvgl_display) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t ret = display_init();
    if (ret != ESP_OK) {
        return ret;
    }
    const display_info_t *info = display_get_info();

    esp_lv_adapter_config_t adapter_config = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    // ThorVG draws the Lottie icon in this task and needs a large stack, PSRAM keeps it out of
    // internal RAM
    adapter_config.task_stack_size = 32 * 1024;
    adapter_config.stack_in_psram = true;
    ESP_GOTO_ON_ERROR(esp_lv_adapter_init(&adapter_config), fail_display, TAG, "LVGL init failed");

    esp_lv_adapter_display_config_t display_config = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(
        info->panel, NULL, info->width, info->height, ESP_LV_ADAPTER_ROTATE_0);
    // The library's mode decides how many frames it takes from the panel, so it follows
    // display.yaml: three with a draw buffer of its own, or two that LVGL draws into directly
    display_config.tear_avoid_mode = info->frame_buffers == 2
                                         ? ESP_LV_ADAPTER_TEAR_AVOID_MODE_DOUBLE_DIRECT
                                         : ESP_LV_ADAPTER_TEAR_AVOID_MODE_TRIPLE_PARTIAL;
    // The draw buffer of the three frame mode holds the whole screen. The library tries internal
    // RAM first, logs that it failed and then takes PSRAM.
    display_config.profile.use_psram = true;
    display_config.profile.buffer_height = info->height;

    lvgl_display = esp_lv_adapter_register_display(&display_config);
    ESP_GOTO_ON_FALSE(lvgl_display, ESP_FAIL, fail_lvgl, TAG, "Display registration failed");

    first_frame_done = false;
    lv_display_add_event_cb(lvgl_display, lvgl_adapter_on_first_frame, LV_EVENT_RENDER_READY, NULL);
    lv_async_call(lvgl_adapter_start_screen, NULL);
    lvgl_adapter_init_touch(info);

    ESP_GOTO_ON_ERROR(esp_lv_adapter_start(), fail_lvgl, TAG, "LVGL task start failed");
    return ESP_OK;

fail_lvgl:
    esp_lv_adapter_deinit();
    lvgl_display = NULL;
#ifndef CONFIG_TOUCH_NONE
    touch_shutdown();
#endif
fail_display:
    display_shutdown();
    return ret;
}

static esp_err_t lvgl_adapter_shutdown(void) {
    if (!lvgl_display) {
        return ESP_ERR_INVALID_STATE;
    }

    ESP_RETURN_ON_ERROR(esp_lv_adapter_deinit(), TAG, "LVGL deinit failed");
    lvgl_display = NULL;
    lvgl_adapter_subjects = NULL;
    lvgl_adapter_weather_shown = 0;
#ifndef CONFIG_TOUCH_NONE
    touch_shutdown(); // LVGL is done with it, the deinit above unregistered it
#endif
    return display_shutdown();
}

supervisor_platform_adapter_t lvgl_adapter = {
    .name = "lvgl",
    .init = lvgl_adapter_init,
    .shutdown = lvgl_adapter_shutdown,
};
