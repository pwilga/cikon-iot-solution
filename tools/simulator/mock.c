#include <time.h>

#include "mock.h"

static void simulator_mock_clock_cb(lv_timer_t *timer) {
    const ui_subjects_t *subjects = lv_timer_get_user_data(timer);
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    lv_subject_set_int(subjects->hour, local.tm_hour);
    lv_subject_set_int(subjects->minute, local.tm_min);
    lv_subject_set_int(subjects->weekday, local.tm_wday);
    lv_subject_set_int(subjects->day, local.tm_mday);
    lv_subject_set_int(subjects->month, local.tm_mon + 1);
}

// Sample weather, networks and buttons, the screen starts empty
static void simulator_mock_samples(const ui_subjects_t *subjects) {
    static const int forecast[UI_FORECAST_DAYS][3] = {
        {UI_WEATHER_PARTLY, 4, -1}, {UI_WEATHER_CLOUDY, 2, -2}, {UI_WEATHER_SNOW, 0, -4},
        {UI_WEATHER_RAIN, 3, 0},    {UI_WEATHER_CLEAR, 5, -1},
    };
    lv_subject_set_int(subjects->net, UI_NET_WIFI | UI_NET_THREAD);
    lv_subject_set_int(subjects->wifi_rssi, -58);
    lv_subject_set_string(subjects->weather_text, "Częściowo pochmurno");
    lv_subject_set_int(subjects->weather_kind, UI_WEATHER_PARTLY);
    lv_subject_set_int(subjects->temp, 3);
    lv_subject_set_int(subjects->feels, -1);
    lv_subject_set_int(subjects->wind, 18);
    lv_subject_set_int(subjects->wind_dir, 225);
    lv_subject_set_int(subjects->humidity, 81);
    lv_subject_set_int(subjects->pressure, 1014);
    lv_subject_set_int(subjects->rain, 30);
    lv_subject_set_int(subjects->rain_mm, 12);
    lv_subject_set_int(subjects->sunrise, 7 * 60 + 42);
    lv_subject_set_int(subjects->sunset, 15 * 60 + 25);
    lv_subject_set_int(subjects->aqi, 3);
    lv_subject_set_int(subjects->pm25, 30);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        lv_subject_set_int(subjects->forecast_kind[i], forecast[i][0]);
        lv_subject_set_int(subjects->forecast_max[i], forecast[i][1]);
        lv_subject_set_int(subjects->forecast_min[i], forecast[i][2]);
    }
    lv_subject_set_int(subjects->weather_ready, 1);
    lv_subject_set_int(subjects->lamp, 1);
    lv_subject_set_int(subjects->strip, 1);

    lv_subject_set_string(subjects->device_name, "s31dev");
    lv_subject_set_string(subjects->device_id, "A1B2C3D4E5F6");
    lv_subject_set_string(subjects->version, "v1.4.2");
    lv_subject_set_string(subjects->idf_version, "6.1.1");
    lv_subject_set_string(subjects->boot_time, "16.12, 08:12");
    lv_subject_set_int(subjects->uptime, (3 * 24 + 4) * 3600 + 17 * 60);
    lv_subject_set_int(subjects->dram_size, 512 * 1024);
    lv_subject_set_int(subjects->dram_free, 182 * 1024);
    lv_subject_set_int(subjects->dram_min, 138 * 1024);
    lv_subject_set_string(subjects->dram_min_at, "14:05");
    lv_subject_set_int(subjects->dram_block, 110 * 1024);
    lv_subject_set_int(subjects->psram_size, 16 * 1024 * 1024);
    lv_subject_set_int(subjects->psram_free, 13002342);
    lv_subject_set_int(subjects->fs_size, 1536 * 1024);
    lv_subject_set_int(subjects->fs_used, 120 * 1024);
    lv_subject_set_string(subjects->chip, "ESP32-S31");
    lv_subject_set_int(subjects->chip_rev, 1);
    lv_subject_set_int(subjects->cores, 2);
    lv_subject_set_int(subjects->cpu_mhz, 320);
    lv_subject_set_int(subjects->chip_temp, 41);
    lv_subject_set_int(subjects->radios, UI_RADIO_WIFI | UI_RADIO_WIFI_6 | UI_RADIO_BT_CLASSIC |
                                             UI_RADIO_BLE | UI_RADIO_BLE_5 | UI_RADIO_IEEE802154);
    lv_subject_set_int(subjects->flash_size, 16 * 1024 * 1024);
    lv_subject_set_string(subjects->ssid, "jasnaiot");
    lv_subject_set_string(subjects->ip, "192.168.1.42");
}

void simulator_mock_start(const ui_subjects_t *subjects) {
    simulator_mock_samples(subjects);
    lv_timer_t *timer = lv_timer_create(simulator_mock_clock_cb, 1000, (void *)subjects);
    lv_timer_ready(timer);
}
