# ESP-NOW adapter: only enable for IDF 6.0+ (5.4 compatibility work in progress)
if(IDF_VERSION_MAJOR GREATER_EQUAL 6)
    idf_component_register(
        SRCS "esp_now_rx.c"
        INCLUDE_DIRS "include"
        PRIV_REQUIRES esp_event
    )

    # It registers itself, nothing calls it by name: without this the linker leaves it out
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-u esp_now_rx_adapter")
endif()
