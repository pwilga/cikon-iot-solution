#pragma once

#include "esp_err.h"
#include "esp_lcd_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Display backend interface
 *
 * One backend per kind of panel. display.c uses the one that type: in display.yaml names, and
 * only that one is compiled.
 */
typedef struct {
    esp_err_t (*init)(esp_lcd_panel_handle_t *out_panel);
    esp_err_t (*shutdown)(esp_lcd_panel_handle_t panel);
    const char *name;
} display_backend_t;

// Backend instances (defined in backend .c files)
extern const display_backend_t display_backend_rgb;

#ifdef __cplusplus
}
#endif
