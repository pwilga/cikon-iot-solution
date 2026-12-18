#pragma once

#include "supervisor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief LVGL adapter for supervisor
 *
 * The screen from the profile's display.yaml with LVGL on it, and the touch panel Kconfig
 * selects. Shows the LVGL demo the profile enables, or the screen of cikon_ui when it enables
 * none, and turns the light named by backlight: on once the first frame is drawn.
 */
extern supervisor_platform_adapter_t lvgl_adapter;

#ifdef __cplusplus
}
#endif
