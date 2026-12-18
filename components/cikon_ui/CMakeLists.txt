# Every component in EXTRA_COMPONENT_DIRS is processed, used or not. A device without LVGL has
# nothing to compile here.
set(UI_SRCS "")
if(CONFIG_ENABLE_SUPERVISOR_LVGL)
    list(APPEND UI_SRCS "ui.c" "ui_home.c" "ui_weather.c" "ui_strip.c"
         "assets/ui_fonts.c" "assets/ui_icons.c" "assets/ui_weather_anim.c")
endif()

idf_component_register(
    SRCS ${UI_SRCS}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
)
