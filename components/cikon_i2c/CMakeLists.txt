idf_component_register(
    SRCS
        "i2c.c"
    INCLUDE_DIRS
        "include"
    REQUIRES
        esp_driver_i2c  # i2c.h hands out an i2c_master_bus_handle_t
)
