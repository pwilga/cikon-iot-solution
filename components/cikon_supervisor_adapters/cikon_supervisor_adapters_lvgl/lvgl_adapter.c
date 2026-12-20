#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_check.h"
#include "esp_log.h"

#include "cmnd.h"
#include "config_manager.h"
#include "display.h"
#include "esp_lv_adapter.h"
#include "lv_demos.h" // IWYU pragma: keep
#include "lvgl.h"
#include "lvgl_adapter.h"
#if CONFIG_ENABLE_SUPERVISOR_NETWORK
#include "network_adapter.h"
#endif
#include "platform_services.h"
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
// The least free DRAM since boot and when it dropped to it, 0 when that is not known
static size_t lvgl_adapter_dram_min = 0;
static time_t lvgl_adapter_dram_min_at = 0;

// A string subject notifies on every set, so it is set only when the text changes
static void lvgl_adapter_set_string(lv_subject_t *subject, const char *text) {
    if (strcmp(lv_subject_get_string(subject), text) != 0) {
        lv_subject_set_string(subject, text);
    }
}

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
// The screen and the network adapter number the links the same way
_Static_assert(UI_NET_WIFI == ACTIVE_LINK_WIFI && UI_NET_ETHERNET == ACTIVE_LINK_ETHERNET &&
                   UI_NET_THREAD == ACTIVE_LINK_THREAD,
               "UI_NET_* and ACTIVE_LINK_* differ");

static void lvgl_adapter_show_networks(void) {
    network_adapter_links_t links;
    network_adapter_get_links(&links);
    lv_subject_set_int(lvgl_adapter_subjects->wifi_rssi, links.wifi_rssi);
    lv_subject_set_int(lvgl_adapter_subjects->net, links.active_links);
    lvgl_adapter_set_string(lvgl_adapter_subjects->ssid, links.wifi_ssid);
    lvgl_adapter_set_string(lvgl_adapter_subjects->ip, links.ip);
}
#endif

static int32_t lvgl_adapter_radios(void) {
    static const struct {
        const char *feature;
        int32_t radio;
    } radios[] = {
        {"wifi", UI_RADIO_WIFI}, {"wifi6", UI_RADIO_WIFI_6}, {"bt", UI_RADIO_BT_CLASSIC},
        {"ble", UI_RADIO_BLE},   {"ble5", UI_RADIO_BLE_5},   {"ieee802154", UI_RADIO_IEEE802154},
    };
    int32_t bits = 0;
    for (const char **feature = get_chip_features(); *feature; feature++) {
        for (size_t i = 0; i < sizeof(radios) / sizeof(radios[0]); i++) {
            if (strcmp(*feature, radios[i].feature) == 0) {
                bits |= radios[i].radio;
            }
        }
    }
    return bits;
}

// What does not change while the device runs
static void lvgl_adapter_show_device_info(void) {
    const ui_subjects_t *s = lvgl_adapter_subjects;
    const device_info_t *info = get_device_info();
    const char *name = config_get()->dev_name;
    const char *idf = info->idf_version;

    lv_subject_set_string(s->device_name, name[0] ? name : info->id);
    lv_subject_set_string(s->device_id, info->id);
    lv_subject_set_string(s->version, info->app_version);
    lv_subject_set_string(s->idf_version, idf[0] == 'v' ? idf + 1 : idf);
    lv_subject_set_string(s->chip, info->chip);
    lv_subject_set_int(s->chip_rev, info->chip_rev); // IDF gives it as major * 100 + minor too
    lv_subject_set_int(s->cores, info->cores);
    lv_subject_set_int(s->flash_size, get_flash_size());
    lv_subject_set_int(s->dram_size, get_dram_size());
    lv_subject_set_int(s->psram_size, get_psram_size());
    lv_subject_set_int(s->radios, lvgl_adapter_radios());
}

// The least free DRAM since boot and when it dropped there: read every second, a lower value than a
// second ago dropped within that second. The first reading is from before the screen, its time is
// not known
static void lvgl_adapter_show_dram_min(time_t now) {
    const ui_subjects_t *s = lvgl_adapter_subjects;
    size_t least = get_dram_min_free_size();
    if (least != lvgl_adapter_dram_min) {
        bool seen = lvgl_adapter_dram_min != 0 && now >= LVGL_ADAPTER_TIME_VALID;
        lvgl_adapter_dram_min_at = seen ? now : 0;
        lvgl_adapter_dram_min = least;
        lv_subject_set_int(s->dram_min, least);
    }

    char text[48] = "";
    if (lvgl_adapter_dram_min_at != 0) {
        time_t at = lvgl_adapter_dram_min_at + lvgl_adapter_utc_offset;
        time_t today = now + lvgl_adapter_utc_offset;
        struct tm local;
        struct tm local_today;
        gmtime_r(&at, &local);
        gmtime_r(&today, &local_today);
        if (local.tm_yday == local_today.tm_yday && local.tm_year == local_today.tm_year) {
            snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
        } else {
            snprintf(text, sizeof(text), "%02d.%02d, %02d:%02d", local.tm_mday, local.tm_mon + 1,
                     local.tm_hour, local.tm_min);
        }
    }
    lvgl_adapter_set_string(s->dram_min_at, text);
}

// Every second, and every 10 seconds what changes slowly
static void lvgl_adapter_show_device(void) {
    static uint8_t lvgl_adapter_device_seconds = 0;
    const ui_subjects_t *s = lvgl_adapter_subjects;
    uint32_t uptime = get_uptime_s();
    time_t now = time(NULL);

    lv_subject_set_int(s->uptime, uptime);
    lv_subject_set_int(s->dram_free, get_dram_free_size());
    lv_subject_set_int(s->psram_free, get_psram_free_size());
    lvgl_adapter_show_dram_min(now);

    if (now >= LVGL_ADAPTER_TIME_VALID) {
        time_t boot = now - uptime + lvgl_adapter_utc_offset;
        struct tm local;
        gmtime_r(&boot, &local);
        char text[48];
        snprintf(text, sizeof(text), "%02d.%02d, %02d:%02d", local.tm_mday, local.tm_mon + 1,
                 local.tm_hour, local.tm_min);
        lvgl_adapter_set_string(s->boot_time, text);
    }

    if (lvgl_adapter_device_seconds++ % 10 != 0) {
        return;
    }
    size_t used = 0;
    size_t total = 0;
    if (get_fs_info(&used, &total)) {
        lv_subject_set_int(s->fs_used, used);
        lv_subject_set_int(s->fs_size, total);
    }
    float temp = 0;
    if (get_chip_temp(&temp)) {
        lv_subject_set_int(s->chip_temp, lroundf(temp));
    }
    lv_subject_set_int(s->cpu_mhz, get_cpu_freq_mhz());
    // It walks the heap, no need every second
    lv_subject_set_int(s->dram_block, get_dram_largest_free_block());
}

// The page asks for it, the supervisor's command does it, as from the web page
static void lvgl_adapter_restart_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    if (lv_subject_get_int(subject) == 1) {
        cmnd_submit("restart", "{}");
    }
}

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
    lvgl_adapter_show_device();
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
    lv_subject_add_observer(lvgl_adapter_subjects->restart, lvgl_adapter_restart_cb, NULL);
    lvgl_adapter_show_device_info();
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
