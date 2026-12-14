#include "esp_log.h"
#include "sdkconfig.h"

#include "touch.h"
#include "touch_backend.h"

#define TAG "cikon:touch"

static esp_lcd_touch_handle_t touch_handle = NULL;

static const touch_backend_t *touch_get_backend(void) {
#ifdef CONFIG_TOUCH_GT911
    return &touch_backend_gt911;
#else
#error "No touch backend configured"
#endif
}

esp_err_t touch_init(uint16_t width, uint16_t height) {
    if (touch_handle) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_ERR_INVALID_STATE;
    }

    const touch_backend_t *backend = touch_get_backend();
    ESP_LOGI(TAG, "Initializing touch: %s", backend->name);
    return backend->init(width, height, &touch_handle);
}

esp_err_t touch_shutdown(void) {
    if (!touch_handle) {
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = touch_get_backend()->shutdown(touch_handle);
    if (err == ESP_OK) {
        touch_handle = NULL;
    }
    return err;
}

esp_lcd_touch_handle_t touch_get_handle(void) { return touch_handle; }
