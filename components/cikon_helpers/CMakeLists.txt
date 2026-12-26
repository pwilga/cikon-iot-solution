idf_component_register(
    SRCS
        "ipv6_helpers.c"
        "json_parser.c"
        "task_helpers.c"
        "time_helpers.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        bootloader_support  # For enum_helpers.h (esp_ota_img_states_t)
    PRIV_REQUIRES
        lwip  # ipv6_helpers.c: lwIP writes the addresses
)
