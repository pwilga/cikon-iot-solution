#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "supervisor.h"

// The weather from OpenWeatherMap. Meant for chips with PSRAM: every fetch takes for a few seconds
// its 32 KB response buffer and the parsed forecast, without PSRAM it all comes out of internal
// RAM. Unless you know what you are doing, do not enable it there.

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
    weather_kind_t kind;
    bool valid;
    int8_t max; // °C
    int8_t min; // °C
} weather_day_t;

typedef struct {
    time_t updated;      // when anything last came
    const char *text;    // now, in Polish
    int32_t utc_offset;  // seconds, local time of the place
    weather_kind_t kind; // now
    weather_day_t days[WEATHER_DAYS];
    char city[32];
    int16_t temp;       // °C
    int16_t feels;      // °C
    uint16_t pressure;  // hPa
    uint16_t wind_kmh;  // km/h
    uint16_t wind_deg;  // where the wind comes from, 0 is north
    uint16_t rain_mm10; // rain and snow in the next hours, tenths of mm
    uint16_t sunrise;   // minutes after local midnight
    uint16_t sunset;    // minutes after local midnight
    uint16_t pm25;      // µg/m³
    uint8_t humidity;   // %
    uint8_t rain_pct;   // chance in the next hours, %
    uint8_t aqi;        // air quality 1 (good) - 5 (very poor), 0 unknown
    bool valid;         // the current weather came at least once
    bool night;         // the sun is down
} weather_t;

// Copies the last weather, false when none came yet
bool weather_adapter_get(weather_t *weather);

extern supervisor_platform_adapter_t weather_adapter;

#ifdef __cplusplus
}
#endif
