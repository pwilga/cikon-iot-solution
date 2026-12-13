#include "esp_check.h"
#include "esp_log.h"

#include "cmnd.h"
#include "display.h"
#include "esp_lv_adapter.h"
#include "lvgl.h"
#include "lvgl_adapter.h"

#if CONFIG_LV_USE_DEMO_WIDGETS
#include "lv_demos.h"
#endif

#define TAG "cikon:adapter:lvgl"

static lv_display_t *lvgl_display = NULL;
static bool first_frame_done = false;

#if CONFIG_LV_USE_DEMO_WIDGETS
// Runs in the LVGL task. The slideshow moves the demo without touch.
static void lvgl_adapter_start_demo(void *arg) {
    (void)arg;
    lv_demo_widgets();
    lv_demo_widgets_start_slideshow();
}
#endif // CONFIG_LV_USE_DEMO_WIDGETS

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
#if CONFIG_LV_USE_DEMO_WIDGETS
    lv_async_call(lvgl_adapter_start_demo, NULL);
#endif

    ESP_GOTO_ON_ERROR(esp_lv_adapter_start(), fail_lvgl, TAG, "LVGL task start failed");
    return ESP_OK;

fail_lvgl:
    esp_lv_adapter_deinit();
    lvgl_display = NULL;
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
    return display_shutdown();
}

supervisor_platform_adapter_t lvgl_adapter = {
    .name = "lvgl",
    .init = lvgl_adapter_init,
    .shutdown = lvgl_adapter_shutdown,
};
