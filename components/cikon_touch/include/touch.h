#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_lcd_touch.h"

#ifdef __cplusplus
extern "C" {
#endif

// width and height are those of the screen the panel lies on
esp_err_t touch_init(uint16_t width, uint16_t height);
esp_err_t touch_shutdown(void);

// NULL until touch_init() succeeds
esp_lcd_touch_handle_t touch_get_handle(void);

#ifdef __cplusplus
}
#endif
