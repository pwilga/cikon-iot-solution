#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_gt911.h"
#include "sdkconfig.h"

#include "i2c.h"
#include "touch_backend.h"

#define TAG "cikon:touch:gt911"
#define TOUCH_BACKEND_GT911_SCL_SPEED_HZ 400000

static esp_lcd_panel_io_handle_t touch_gt911_io = NULL;

static esp_err_t touch_backend_gt911_init(uint16_t width, uint16_t height,
                                          esp_lcd_touch_handle_t *out_handle) {
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_get_bus(CONFIG_TOUCH_I2C_BUS, &bus), TAG, "No I2C bus %d",
                        CONFIG_TOUCH_I2C_BUS);

    esp_lcd_panel_io_i2c_config_t io_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    io_config.scl_speed_hz = TOUCH_BACKEND_GT911_SCL_SPEED_HZ;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_config, &touch_gt911_io), TAG,
                        "IO setup failed");

    // No reset or interrupt line: the controller keeps the address it started with and is polled
    esp_lcd_touch_config_t config = {
        .x_max = width,
        .y_max = height,
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
    };

    esp_err_t ret = esp_lcd_touch_new_i2c_gt911(touch_gt911_io, &config, out_handle);
    if (ret != ESP_OK) {
        esp_lcd_panel_io_del(touch_gt911_io);
        touch_gt911_io = NULL;
    }
    return ret;
}

static esp_err_t touch_backend_gt911_shutdown(esp_lcd_touch_handle_t handle) {
    ESP_RETURN_ON_ERROR(esp_lcd_touch_del(handle), TAG, "Driver delete failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_del(touch_gt911_io), TAG, "IO delete failed");
    touch_gt911_io = NULL;
    return ESP_OK;
}

const touch_backend_t touch_backend_gt911 = {
    .init = touch_backend_gt911_init,
    .shutdown = touch_backend_gt911_shutdown,
    .name = "gt911",
};
