#pragma once

#include "supervisor.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief LVGL adapter for supervisor
 *
 * The screen from the profile's display.yaml with LVGL on it. Shows LVGL's widgets demo when the
 * profile enables it, and turns the light named by backlight: on once the first frame is drawn.
 */
extern supervisor_platform_adapter_t lvgl_adapter;

#ifdef __cplusplus
}
#endif
