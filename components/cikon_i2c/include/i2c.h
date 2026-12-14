#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define I2C_BUS_COUNT 2

// A bus on its Kconfig pins, shared by everything connected to it. Created by the first call.
// ESP_ERR_NOT_FOUND when the bus has no pins set.
esp_err_t i2c_get_bus(uint8_t number, i2c_master_bus_handle_t *out_handle);

// Returns how many devices answered, writes up to max_count of their addresses
size_t i2c_scan(uint8_t number, uint8_t *out_addresses, size_t max_count);

#ifdef __cplusplus
}
#endif
