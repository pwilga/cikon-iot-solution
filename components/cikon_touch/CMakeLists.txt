# Every component in EXTRA_COMPONENT_DIRS is processed, used or not. A device without a touch
# panel has nothing to compile here.
set(TOUCH_SRCS "")
if(CONFIG_TOUCH_GT911)
    list(APPEND TOUCH_SRCS "touch.c" "touch_backend_gt911.c")
endif()

idf_component_register(
    SRCS ${TOUCH_SRCS}
    INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_lcd  # the panel IO the GT911 driver talks through
)
