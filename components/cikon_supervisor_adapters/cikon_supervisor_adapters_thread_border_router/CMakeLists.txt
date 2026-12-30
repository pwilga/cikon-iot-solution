# Settings of its own, kept in NVS (setconf). The early pass that only collects requirements has no
# build directory to write to
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    get_property(CONFIG_FIELDS_DIR GLOBAL PROPERTY CIKON_CONFIG_FIELDS_DIR)
    file(CONFIGURE OUTPUT "${CONFIG_FIELDS_DIR}/thread_br_fields.h" CONTENT
         "#define THREAD_BR_FIELDS(STR, U8, U16, U32, U64) STR(thread_br_pref, 5, \"med\")\n")
    cikon_config_add_fields(thread_br_fields.h THREAD_BR_FIELDS)
endif()

idf_component_register(
    SRCS "thread_border_router_adapter.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES
        esp_netif
        lwip
        openthread
        esp_driver_uart
        esp_coex
)

# It registers itself, nothing calls it by name: without this the linker leaves it out
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u thread_border_router_adapter")
