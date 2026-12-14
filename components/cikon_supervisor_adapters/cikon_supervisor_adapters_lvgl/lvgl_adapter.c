#include "esp_check.h"
#include "esp_log.h"

#include "cmnd.h"
#include "display.h"
#include "esp_lv_adapter.h"
#include "lv_demos.h" // IWYU pragma: keep
#include "lvgl.h"
#include "lvgl_adapter.h"
#ifndef CONFIG_TOUCH_NONE
#include "touch.h"
#endif

#define TAG "cikon:adapter:lvgl"

static lv_display_t *lvgl_display = NULL;
static bool first_frame_done = false;

// Runs in the LVGL task
static void lvgl_adapter_start_demo(void *arg) {
    (void)arg;
#if CONFIG_LV_USE_DEMO_BENCHMARK // turns the widgets demo on too, so it is checked first
    lv_demo_benchmark();
#elif CONFIG_LV_USE_DEMO_MUSIC
    lv_demo_music();
#elif CONFIG_LV_USE_DEMO_STRESS
    lv_demo_stress();
#elif CONFIG_LV_USE_DEMO_WIDGETS
    lv_demo_widgets();
#endif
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
    lv_async_call(lvgl_adapter_start_demo, NULL);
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
