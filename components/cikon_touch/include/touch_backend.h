#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Touch backend interface
 *
 * One backend per touch controller. touch.c uses the one Kconfig selects, and only that one is
 * compiled.
 */
typedef struct {
    esp_err_t (*init)(uint16_t width, uint16_t height, esp_lcd_touch_handle_t *out_handle);
    esp_err_t (*shutdown)(esp_lcd_touch_handle_t handle);
    const char *name;
} touch_backend_t;

// Backend instances (defined in backend .c files)
extern const touch_backend_t touch_backend_gt911;

#ifdef __cplusplus
}
#endif
