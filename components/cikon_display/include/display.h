#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    esp_lcd_panel_handle_t panel;
    uint16_t width;
    uint16_t height;
    uint8_t frame_buffers; // frames the panel keeps in memory, 2 or 3
    const char *backlight; // command name of the light behind the screen, NULL when it has none
} display_info_t;

esp_err_t display_init(void);
esp_err_t display_shutdown(void);

// NULL until display_init() succeeds
const display_info_t *display_get_info(void);

#ifdef __cplusplus
}
#endif
