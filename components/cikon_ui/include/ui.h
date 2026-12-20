#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// Bits of the net subject: the networks the device is on
#define UI_NET_WIFI (1 << 0)
#define UI_NET_ETHERNET (1 << 1)
#define UI_NET_THREAD (1 << 2)

// Bits of the radios subject: the radios of the chip
#define UI_RADIO_WIFI (1 << 0)
#define UI_RADIO_WIFI_6 (1 << 1)
#define UI_RADIO_BT_CLASSIC (1 << 2)
#define UI_RADIO_BLE (1 << 3)
#define UI_RADIO_BLE_5 (1 << 4)
#define UI_RADIO_IEEE802154 (1 << 5)

// The forecast shows this many days after today
#define UI_FORECAST_DAYS 5

// Values of the forecast kind subjects, they pick the icon of the day
typedef enum {
    UI_WEATHER_CLEAR,
    UI_WEATHER_PARTLY,
    UI_WEATHER_CLOUDY,
    UI_WEATHER_RAIN,
    UI_WEATHER_SNOW,
} ui_weather_kind_t;

// What the screen shows. The caller sets the values, the screen follows. Until weather_ready is set
// the weather shows only grey icons and units.
typedef struct {
    lv_subject_t *hour;          // int, 0-23
    lv_subject_t *minute;        // int, 0-59
    lv_subject_t *weekday;       // int, 0 is Sunday like tm_wday
    lv_subject_t *day;           // int, 1-31
    lv_subject_t *month;         // int, 1-12
    lv_subject_t *net;           // int, UI_NET_* bits
    lv_subject_t *wifi_rssi;     // int, dBm
    lv_subject_t *weather_ready; // int, 0 until the first weather arrives
    lv_subject_t *weather_kind;  // int, ui_weather_kind_t of now
    lv_subject_t *night;         // int, 1 between sunset and sunrise
    lv_subject_t *weather_text;  // string, e.g. the condition
    lv_subject_t *temp;          // int, °C
    lv_subject_t *feels;         // int, °C
    lv_subject_t *wind;          // int, km/h
    lv_subject_t *wind_dir;      // int, degrees the wind comes from, 0 is north
    lv_subject_t *humidity;      // int, %
    lv_subject_t *pressure;      // int, hPa
    lv_subject_t *rain;          // int, % chance
    lv_subject_t *rain_mm;       // int, tenths of mm in the next hours
    lv_subject_t *sunrise;       // int, minutes after midnight
    lv_subject_t *sunset;        // int, minutes after midnight
    lv_subject_t *aqi;           // int, 1 good to 5 very poor, 0 unknown
    lv_subject_t *pm25;          // int, µg/m³
    // The days after today, the screen names them from the weekday
    lv_subject_t *forecast_kind[UI_FORECAST_DAYS]; // int, ui_weather_kind_t
    lv_subject_t *forecast_max[UI_FORECAST_DAYS];  // int, °C
    lv_subject_t *forecast_min[UI_FORECAST_DAYS];  // int, °C
    lv_subject_t *lamp;                            // int, 1 on. The buttons write the lights too
    lv_subject_t *ceiling;                         // int
    lv_subject_t *strip;                           // int
    // The device page, the sizes in bytes
    lv_subject_t *device_name; // string
    lv_subject_t *device_id;   // string, e.g. "A1B2C3D4E5F6", the PSKd of the Thread joiner
    lv_subject_t *version;     // string, of the firmware
    lv_subject_t *idf_version; // string
    lv_subject_t *uptime;      // int, seconds
    lv_subject_t *boot_time;   // string, when it started, e.g. "16.12, 08:12"
    lv_subject_t *dram_free;   // int
    lv_subject_t *dram_size;   // int
    lv_subject_t *dram_min;    // int, the least free since boot, 0 hides it
    lv_subject_t *dram_min_at; // string, e.g. "14:05" or "16.12, 14:05", empty when unknown
    lv_subject_t *dram_block;  // int, the largest free block, 0 hides it
    lv_subject_t *psram_free;  // int, the PSRAM line hides while the size is 0
    lv_subject_t *psram_size;  // int
    lv_subject_t *fs_used;     // int, the file system line hides while the size is 0
    lv_subject_t *fs_size;     // int
    lv_subject_t *chip;        // string, e.g. "ESP32-S31"
    lv_subject_t *chip_rev;    // int, major * 100 + minor
    lv_subject_t *cores;       // int, 0 hides it, like the two below
    lv_subject_t *cpu_mhz;     // int
    lv_subject_t *chip_temp;   // int, °C
    lv_subject_t *radios;      // int, UI_RADIO_* bits
    lv_subject_t *flash_size;  // int
    lv_subject_t *ssid;        // string, of the Wi-Fi the device is on
    lv_subject_t *ip;          // string, of the uplink
    lv_subject_t *restart;     // int, the screen sets 1 when the restart button is held
} ui_subjects_t;

// Builds the pages on the active screen of the default display
const ui_subjects_t *ui_create(void);

#ifdef __cplusplus
}
#endif
