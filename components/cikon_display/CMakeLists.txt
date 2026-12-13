# The screen this device has comes from a per-profile display.yaml, turned into C at configure
# time by tools/display_gen.py. Only the backend its type: names is compiled.
idf_build_get_property(DEVICE_CONFIG_DIR DEVICE_CONFIG_DIR)
if(NOT DEVICE_CONFIG_DIR)
    message(FATAL_ERROR "cikon_display: DEVICE_CONFIG_DIR is not set, so there is nowhere to look "
                        "for display.yaml. The project root is expected to set it with "
                        "idf_build_set_property(DEVICE_CONFIG_DIR ...).")
endif()

set(DISPLAY_CONFIG_YAML "${DEVICE_CONFIG_DIR}/cikon_display/display.yaml")
set(DISPLAY_CONFIG_GEN "${CMAKE_CURRENT_LIST_DIR}/tools/display_gen.py")

# Every component in EXTRA_COMPONENT_DIRS is processed, used or not. A device without a screen
# has no display.yaml and nothing to generate, so it gets an empty component.
if(NOT EXISTS "${DISPLAY_CONFIG_YAML}" AND NOT CONFIG_ENABLE_SUPERVISOR_LVGL)
    idf_component_register()
    return()
endif()

if(NOT EXISTS "${DISPLAY_CONFIG_YAML}")
    message(FATAL_ERROR
        "cikon_display: no display.yaml for this device profile.\n"
        "  Expected:\n"
        "    ${DISPLAY_CONFIG_YAML}\n"
        "  A device without a screen needs CONFIG_ENABLE_SUPERVISOR_LVGL=n.\n")
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${DISPLAY_CONFIG_YAML}" "${DISPLAY_CONFIG_GEN}")

# ESP-IDF's own interpreter, not the system one: display_gen.py needs PyYAML
idf_build_get_property(python PYTHON)
execute_process(
    COMMAND "${python}" "${DISPLAY_CONFIG_GEN}" "${DISPLAY_CONFIG_YAML}"
            --out-header "${CMAKE_CURRENT_BINARY_DIR}/display_generated.h"
    OUTPUT_VARIABLE DISPLAY_TYPE
    ERROR_VARIABLE DISPLAY_GEN_ERROR
    RESULT_VARIABLE DISPLAY_GEN_RESULT
    OUTPUT_STRIP_TRAILING_WHITESPACE)

if(NOT DISPLAY_GEN_RESULT EQUAL 0)
    message(FATAL_ERROR "cikon_display: ${DISPLAY_GEN_ERROR}")
endif()

idf_component_register(
    SRCS
        "display.c"
        "display_backend_${DISPLAY_TYPE}.c"
    INCLUDE_DIRS
        "include"
    PRIV_INCLUDE_DIRS
        "${CMAKE_CURRENT_BINARY_DIR}"
    REQUIRES
        esp_lcd  # display.h hands out an esp_lcd_panel_handle_t
)
