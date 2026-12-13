#include "esp_log.h"

#include "display.h"
#include "display_backend.h"
#include "display_generated.h"

#define TAG "cikon:display"

static display_info_t display_info = {
    .width = DISPLAY_WIDTH,
    .height = DISPLAY_HEIGHT,
    .frame_buffers = DISPLAY_FRAME_BUFFERS,
    .backlight = DISPLAY_BACKLIGHT,
};

static const display_backend_t *display_get_backend(void) {
#ifdef DISPLAY_TYPE_RGB
    return &display_backend_rgb;
#else
#error "No display backend configured"
#endif
}

esp_err_t display_init(void) {
    if (display_info.panel) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_ERR_INVALID_STATE;
    }

    const display_backend_t *backend = display_get_backend();
    ESP_LOGI(TAG, "Initializing display: %s %dx%d", backend->name, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    return backend->init(&display_info.panel);
}

esp_err_t display_shutdown(void) {
    if (!display_info.panel) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = display_get_backend()->shutdown(display_info.panel);
    if (err == ESP_OK) {
        display_info.panel = NULL;
    }
    return err;
}

const display_info_t *display_get_info(void) { return display_info.panel ? &display_info : NULL; }
