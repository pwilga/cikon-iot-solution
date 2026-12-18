#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "supervisor.h"

// The weather from OpenWeatherMap. Meant for chips with PSRAM: every fetch takes about 120 KB for
// a few seconds (TLS and the parsed forecast), without PSRAM it all comes out of internal RAM.
// Unless you know what you are doing, do not enable it there.

#ifdef __cplusplus
extern "C" {
#endif

// The forecast covers this many days after today
#define WEATHER_DAYS 5

// From the mildest to the worst, a day shows the worst it has
typedef enum {
    WEATHER_CLEAR,
    WEATHER_PARTLY,
    WEATHER_CLOUDY,
    WEATHER_RAIN,
    WEATHER_SNOW,
} weather_kind_t;

typedef struct {
    bool valid;
    weather_kind_t kind;
    int8_t max; // °C
    int8_t min; // °C
} weather_day_t;

typedef struct {
    bool valid;          // the current weather came at least once
    time_t updated;      // when anything last came
    int32_t utc_offset;  // seconds, local time of the place
    int16_t temp;        // °C
    int16_t feels;       // °C
    uint8_t humidity;    // %
    uint16_t pressure;   // hPa
    uint16_t wind_kmh;   // km/h
    uint16_t wind_deg;   // where the wind comes from, 0 is north
    uint8_t rain_pct;    // chance in the next hours, %
    uint16_t rain_mm10;  // rain and snow in the next hours, tenths of mm
    uint16_t sunrise;    // minutes after local midnight
    uint16_t sunset;     // minutes after local midnight
    weather_kind_t kind; // now
    bool night;          // the sun is down
    const char *text;    // now, in Polish
    uint8_t aqi;         // air quality 1 (good) - 5 (very poor), 0 unknown
    uint16_t pm25;       // µg/m³
    char city[32];
    weather_day_t days[WEATHER_DAYS];
} weather_t;

// Copies the last weather, false when none came yet
bool weather_adapter_get(weather_t *weather);

extern supervisor_platform_adapter_t weather_adapter;

#ifdef __cplusplus
}
#endif
