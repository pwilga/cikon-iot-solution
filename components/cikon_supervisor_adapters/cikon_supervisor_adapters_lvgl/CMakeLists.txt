set(lvgl_adapter_srcs "lvgl_adapter.c")

if(CONFIG_LV_USE_CUSTOM_MALLOC)
    list(APPEND lvgl_adapter_srcs "lvgl_adapter_mem.c")
endif()

idf_component_register(
    SRCS
        ${lvgl_adapter_srcs}
    INCLUDE_DIRS
        "include"
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u lvgl_adapter")

# Only LVGL calls the memory functions, and it is linked after this component. Without this the
# linker does not take them.
if(CONFIG_LV_USE_CUSTOM_MALLOC)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u lv_malloc_core")
endif()
