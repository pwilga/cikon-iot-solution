#ifndef LV_CONF_H
#define LV_CONF_H

// The same as the board: RGB565 and a 30 FPS refresh
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
#define LV_DEF_REFR_PERIOD 33

#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

// The symbols cikon_ui's own fonts fall back to
#define LV_FONT_MONTSERRAT_24 1

#define LV_USE_SDL 1
#define LV_SDL_INCLUDE_PATH <SDL.h>

// Files from the disk, the high_res demo reads its PNG images this way
#define LV_USE_FS_STDIO 1
#define LV_FS_STDIO_LETTER 'A'
#define LV_FS_DEFAULT_DRIVER_LETTER 'A'
#define LV_USE_LODEPNG 1
#define LV_CACHE_DEF_SIZE (16 * 1024 * 1024)
#define LV_IMAGE_HEADER_CACHE_DEF_CNT 32

#define LV_FONT_FMT_TXT_LARGE 1

// Lottie animations, ThorVG is C++
#define LV_USE_FLOAT 1
#define LV_USE_MATRIX 1
#define LV_USE_VECTOR_GRAPHIC 1
#define LV_USE_THORVG_INTERNAL 1
#define LV_USE_THORVG 1
#define LV_USE_LOTTIE 1

// The high_res demo was written for LVGL 9.5 and uses lv_array_t
#define LV_USE_PRIVATE_API 1

#define LV_USE_DEMO_HIGH_RES 1

// LVGL builds its 300 examples otherwise. The demos stay on, high_res needs LV_BUILD_DEMOS.
#define LV_BUILD_EXAMPLES 0

#endif
