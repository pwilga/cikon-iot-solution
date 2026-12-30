idf_component_register(
    SRCS
        "led_indicator.c"
    INCLUDE_DIRS
        "include"
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u led_indicator_adapter")
