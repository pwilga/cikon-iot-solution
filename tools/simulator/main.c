#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#include "lvgl.h"

#include "lv_demos_ext.h"
#include "mock.h"
#include "ui.h"

#define SIMULATOR_WIDTH 1024
#define SIMULATOR_HEIGHT 600

typedef struct {
    const char *name;
    void (*start)(void);
} simulator_app_t;

static void simulator_start_ui(void) { simulator_mock_start(ui_create()); }

static void simulator_start_high_res(void) {
    lv_demo_high_res(SIMULATOR_ASSETS_PATH,
                     SIMULATOR_ASSETS_PATH "/img_lv_demo_high_res_lvgl_logo.png", NULL, NULL);
}

static const simulator_app_t simulator_apps[] = {
    {"ui", simulator_start_ui},
    {"high_res", simulator_start_high_res},
};

// simulator [app] [width height]
int main(int argc, char *argv[]) {
    const char *name = argc > 1 ? argv[1] : simulator_apps[0].name;
    const simulator_app_t *app = NULL;
    for (size_t i = 0; i < sizeof(simulator_apps) / sizeof(simulator_apps[0]); i++) {
        if (strcmp(name, simulator_apps[i].name) == 0) {
            app = &simulator_apps[i];
        }
    }
    if (app == NULL) {
        fprintf(stderr, "Unknown app '%s', one of:", name);
        for (size_t i = 0; i < sizeof(simulator_apps) / sizeof(simulator_apps[0]); i++) {
            fprintf(stderr, " %s", simulator_apps[i].name);
        }
        fprintf(stderr, "\n");
        return 1;
    }

    int32_t width = argc > 3 ? atoi(argv[2]) : SIMULATOR_WIDTH;
    int32_t height = argc > 3 ? atoi(argv[3]) : SIMULATOR_HEIGHT;

    lv_init();
    lv_tick_set_cb(SDL_GetTicks);

    lv_sdl_window_create(width, height);
    lv_sdl_mouse_create();

    app->start();

    while (lv_display_get_next(NULL) != NULL) {
        lv_delay_ms(lv_timer_handler());
    }

    return 0;
}
