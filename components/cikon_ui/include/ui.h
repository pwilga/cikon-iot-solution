#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// Bits of the net subject: the networks the device is on
#define UI_NET_WIFI (1 << 0)
#define UI_NET_ETHERNET (1 << 1)
#define UI_NET_THREAD (1 << 2)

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
    lv_subject_t *city;          // string
    lv_subject_t *net;           // int, UI_NET_* bits
    lv_subject_t *wifi_ssid;     // string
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
} ui_subjects_t;

// Builds the screen on the active screen of the default display
const ui_subjects_t *ui_create(void);

#ifdef __cplusplus
}
#endif
