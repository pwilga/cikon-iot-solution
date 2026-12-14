#include "esp_log.h"
#include "sdkconfig.h"

#include "i2c.h"

#define TAG "cikon:i2c"
#define I2C_SCAN_TIMEOUT_MS 50

static const int i2c_sda_gpios[I2C_BUS_COUNT] = {CONFIG_I2C0_SDA_GPIO, CONFIG_I2C1_SDA_GPIO};
static const int i2c_scl_gpios[I2C_BUS_COUNT] = {CONFIG_I2C0_SCL_GPIO, CONFIG_I2C1_SCL_GPIO};

static i2c_master_bus_handle_t i2c_handles[I2C_BUS_COUNT];

esp_err_t i2c_get_bus(uint8_t number, i2c_master_bus_handle_t *out_handle) {
    if (number >= I2C_BUS_COUNT || i2c_sda_gpios[number] < 0) {
        return ESP_ERR_NOT_FOUND;
    }

    if (i2c_handles[number] == NULL) {
        const i2c_master_bus_config_t config = {
            .i2c_port = number,
            .sda_io_num = i2c_sda_gpios[number],
            .scl_io_num = i2c_scl_gpios[number],
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,
        };

        esp_err_t err = i2c_new_master_bus(&config, &i2c_handles[number]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to create bus %u: %s", number, esp_err_to_name(err));
            return err;
        }
    }

    *out_handle = i2c_handles[number];
    return ESP_OK;
}

size_t i2c_scan(uint8_t number, uint8_t *out_addresses, size_t max_count) {
    i2c_master_bus_handle_t handle;
    if (i2c_get_bus(number, &handle) != ESP_OK) {
        return 0;
    }

    size_t found = 0;

    // Addresses below 0x08 and above 0x77 are reserved
    for (uint8_t address = 0x08; address <= 0x77; address++) {
        if (i2c_master_probe(handle, address, I2C_SCAN_TIMEOUT_MS) != ESP_OK) {
            continue;
        }
        if (found < max_count) {
            out_addresses[found] = address;
        }
        found++;
    }

    return found;
}
