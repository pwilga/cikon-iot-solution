idf_component_register(
    SRCS
        "weather.c"
    INCLUDE_DIRS
        "include"
    PRIV_REQUIRES
        esp_http_client
        nvs_flash
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u weather_adapter")
