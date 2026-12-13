#include "esp_check.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"

#include "display_backend.h"
#include "display_generated.h" // DISPLAY_RGB_PANEL_CONFIG

#define TAG "cikon:display:rgb"

static esp_err_t display_backend_rgb_init(esp_lcd_panel_handle_t *out_panel) {
    const esp_lcd_rgb_panel_config_t config = DISPLAY_RGB_PANEL_CONFIG;
    esp_lcd_panel_handle_t panel = NULL;

    ESP_RETURN_ON_ERROR(esp_lcd_new_rgb_panel(&config, &panel), TAG, "New RGB panel failed");

    esp_err_t err = esp_lcd_panel_reset(panel);
    if (err == ESP_OK) {
        err = esp_lcd_panel_init(panel);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Panel init failed: %s", esp_err_to_name(err));
        esp_lcd_panel_del(panel);
        return err;
    }

    *out_panel = panel;
    return ESP_OK;
}

static esp_err_t display_backend_rgb_shutdown(esp_lcd_panel_handle_t panel) {
    return esp_lcd_panel_del(panel);
}

const display_backend_t display_backend_rgb = {
    .init = display_backend_rgb_init,
    .shutdown = display_backend_rgb_shutdown,
    .name = "rgb",
};
