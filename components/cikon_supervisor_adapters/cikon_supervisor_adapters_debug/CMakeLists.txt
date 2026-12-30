set(srcs "debug.c")

if(CONFIG_DEBUG_CONSOLE)
    list(APPEND srcs "debug_console.c")
endif()

idf_component_register(
    SRCS
        ${srcs}
    INCLUDE_DIRS
        "include"
    PRIV_INCLUDE_DIRS
        "private_include"
    PRIV_REQUIRES
        console
        esp_stdio
        spi_flash
        app_update
        espcoredump
        esp_netif
        lwip
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u debug_adapter")
