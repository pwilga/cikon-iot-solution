# Every component in EXTRA_COMPONENT_DIRS is processed, used or not. A device without LVGL has
# nothing to compile here.
set(UI_SRCS "")
if(CONFIG_ENABLE_SUPERVISOR_LVGL)
    list(APPEND UI_SRCS "ui.c" "ui_page_home.c" "ui_page_device.c" "ui_card_weather.c" "ui_sheet_strip.c"
         "ui_screen_saver.c" "assets/ui_fonts.c" "assets/ui_icons.c" "assets/ui_weather_anim.c")
    # The Thread page only where Thread runs
    if(CONFIG_OPENTHREAD_ENABLED)
        list(APPEND UI_SRCS "ui_page_thread.c" "ui_dialog_thread.c")
    endif()
endif()

idf_component_register(
    SRCS ${UI_SRCS}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "private_include"
)
