#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h" // IWYU pragma: keep
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#include "cJSON.h"

#include "bits_helper.h"
#include "cmnd.h"
#include "platform_services.h"
#include "weather_adapter.h"

#if !CONFIG_SPIRAM
#warning "Weather without PSRAM: every fetch takes its response and forecast from internal RAM"
#endif

#define TAG "cikon:adapter:weather"

// Plain HTTP: the weather is public, and TLS would work in PSRAM while the screen reads its frame
// from there. The key goes in the clear.
#define WEATHER_ADAPTER_URL "http://api.openweathermap.org/data/2.5/"
#define WEATHER_ADAPTER_NVS "weather"
// The forecast is about 17 KB
#define WEATHER_ADAPTER_BODY_MAX (32 * 1024)
// Internal RAM, only while a fetch runs
#define WEATHER_ADAPTER_TASK_STACK (4 * 1024)
#define WEATHER_ADAPTER_TASK_PRIORITY 2
#define WEATHER_ADAPTER_TIMEOUT_MS 10000
// As often as SUPERVISOR_INTERVAL_10M and SUPERVISOR_INTERVAL_2H fetch them. The internet coming
// back fetches only what is older, what an interval missed, so a link that drops every half a
// minute does not fetch more often.
#define WEATHER_ADAPTER_CURRENT_EVERY_S (10 * 60)
#define WEATHER_ADAPTER_FORECAST_EVERY_S (2 * 60 * 60)

#define WEATHER_ADAPTER_DAY_SECONDS 86400
// A clock before this has not been set yet
#define WEATHER_ADAPTER_TIME_VALID 1600000000
// The hours of a day that decide its icon
#define WEATHER_ADAPTER_DAYTIME_FIRST 6
#define WEATHER_ADAPTER_DAYTIME_LAST 21

typedef struct {
    char *data;
    size_t length;
} weather_adapter_body_t;

static SemaphoreHandle_t weather_adapter_mutex;
static bool weather_adapter_enabled; // between init and shutdown, the supervisor alone
// Under the mutex: what is asked for and not fetched yet, the current weather with the air and the
// forecast, and the task that fetches it, NULL while none runs
static bool weather_adapter_want_current;
static bool weather_adapter_want_forecast;
static TaskHandle_t weather_adapter_task;
// Under the mutex: the command writes the settings, the task writes the weather and the uptime of
// its last good current weather and forecast, 0 before the first
static weather_t weather_adapter_weather;
static uint32_t weather_adapter_current_fetched_s;
static uint32_t weather_adapter_forecast_fetched_s;
static char weather_adapter_key[48];
static char weather_adapter_lat[16];
static char weather_adapter_lon[16];

// ---- parsing ----

static const cJSON *weather_adapter_item(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

static double weather_adapter_number(const cJSON *object, const char *name, double fallback) {
    const cJSON *item = weather_adapter_item(object, name);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

static long weather_adapter_day(time_t time, int32_t utc_offset) {
    return (long)(((long long)time + utc_offset) / WEATHER_ADAPTER_DAY_SECONDS);
}

static uint16_t weather_adapter_minutes(time_t time, int32_t utc_offset) {
    long long seconds = ((long long)time + utc_offset) % WEATHER_ADAPTER_DAY_SECONDS;
    if (seconds < 0) {
        seconds += WEATHER_ADAPTER_DAY_SECONDS;
    }
    return (uint16_t)(seconds / 60);
}

static weather_kind_t weather_adapter_kind(int id) {
    if ((id >= 600 && id < 700) || id == 511) {
        return WEATHER_SNOW;
    }
    if (id >= 200 && id < 600) {
        return WEATHER_RAIN;
    }
    if (id == 800) {
        return WEATHER_CLEAR;
    }
    if (id == 801 || id == 802) {
        return WEATHER_PARTLY;
    }
    return WEATHER_CLOUDY;
}

// Short enough for one line on the screen
static const char *weather_adapter_text(int id) {
    static const struct {
        int16_t first, last;
        const char *text;
    } texts[] = {
        {200, 232, "Burza"},
        {300, 321, "Mżawka"},
        {500, 500, "Słaby deszcz"},
        {501, 501, "Deszcz"},
        {502, 504, "Ulewa"},
        {511, 511, "Marznący deszcz"},
        {520, 531, "Przelotny deszcz"},
        {600, 600, "Słaby śnieg"},
        {601, 601, "Śnieg"},
        {602, 602, "Śnieżyca"},
        {611, 616, "Deszcz ze śniegiem"},
        {620, 622, "Przelotny śnieg"},
        {701, 701, "Zamglenie"},
        {711, 711, "Dym"},
        {721, 721, "Zamglenie"},
        {741, 741, "Mgła"},
        {731, 762, "Pył"},
        {771, 771, "Szkwał"},
        {781, 781, "Trąba powietrzna"},
        {800, 800, "Bezchmurnie"},
        {801, 801, "Zachmurzenie małe"},
        {802, 802, "Częściowo pochmurno"},
        {803, 803, "Pochmurno"},
        {804, 804, "Zachmurzenie duże"},
    };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
        if (id >= texts[i].first && id <= texts[i].last) {
            return texts[i].text;
        }
    }
    return "";
}

static bool weather_adapter_parse_current(const cJSON *root, weather_t *weather) {
    const cJSON *main = weather_adapter_item(root, "main");
    const cJSON *wind = weather_adapter_item(root, "wind");
    const cJSON *sys = weather_adapter_item(root, "sys");
    const cJSON *condition = cJSON_GetArrayItem(weather_adapter_item(root, "weather"), 0);
    const cJSON *icon = weather_adapter_item(condition, "icon");
    const cJSON *name = weather_adapter_item(root, "name");
    if (!cJSON_IsNumber(weather_adapter_item(main, "temp")) || condition == NULL) {
        return false;
    }

    int32_t offset = (int32_t)weather_adapter_number(root, "timezone", 0);
    int id = (int)weather_adapter_number(condition, "id", 804);
    weather->utc_offset = offset;
    weather->temp = (int16_t)lround(weather_adapter_number(main, "temp", 0));
    weather->feels = (int16_t)lround(weather_adapter_number(main, "feels_like", 0));
    weather->humidity = (uint8_t)lround(weather_adapter_number(main, "humidity", 0));
    weather->pressure = (uint16_t)lround(weather_adapter_number(main, "pressure", 0));
    weather->wind_kmh = (uint16_t)lround(weather_adapter_number(wind, "speed", 0) * 3.6);
    weather->wind_deg = (uint16_t)lround(weather_adapter_number(wind, "deg", 0)) % 360;
    weather->sunrise =
        weather_adapter_minutes((time_t)weather_adapter_number(sys, "sunrise", 0), offset);
    weather->sunset =
        weather_adapter_minutes((time_t)weather_adapter_number(sys, "sunset", 0), offset);
    weather->kind = weather_adapter_kind(id);
    weather->text = weather_adapter_text(id);
    weather->night = cJSON_IsString(icon) && strchr(icon->valuestring, 'n') != NULL;
    if (cJSON_IsString(name) && name->valuestring[0] != '\0') {
        strncpy(weather->city, name->valuestring, sizeof(weather->city) - 1);
        weather->city[sizeof(weather->city) - 1] = '\0';
    }
    weather->valid = true;
    return true;
}

static bool weather_adapter_parse_air(const cJSON *root, weather_t *weather) {
    const cJSON *first = cJSON_GetArrayItem(weather_adapter_item(root, "list"), 0);
    const cJSON *main = weather_adapter_item(first, "main");
    if (!cJSON_IsNumber(weather_adapter_item(main, "aqi"))) {
        return false;
    }
    weather->aqi = (uint8_t)weather_adapter_number(main, "aqi", 0);
    weather->pm25 = (uint16_t)lround(
        weather_adapter_number(weather_adapter_item(first, "components"), "pm2_5", 0));
    return true;
}

// An entry every 3 hours: a day gets the highest and the lowest temperature of its entries and
// the worst weather of its daytime ones
static bool weather_adapter_parse_forecast(const cJSON *root, time_t now, weather_t *weather) {
    const cJSON *list = weather_adapter_item(root, "list");
    const cJSON *first = cJSON_GetArrayItem(list, 0);
    if (first == NULL) {
        return false;
    }
    int32_t offset =
        (int32_t)weather_adapter_number(weather_adapter_item(root, "city"), "timezone", 0);
    if (now < WEATHER_ADAPTER_TIME_VALID) {
        now = (time_t)weather_adapter_number(first, "dt", 0);
    }

    struct {
        bool any, daytime;
        weather_kind_t all_kind, daytime_kind;
        double max, min;
    } days[WEATHER_DAYS] = {0};

    long today = weather_adapter_day(now, offset);
    const cJSON *entry;
    cJSON_ArrayForEach(entry, list) {
        time_t dt = (time_t)weather_adapter_number(entry, "dt", 0);
        long index = weather_adapter_day(dt, offset) - today - 1;
        if (index < 0 || index >= WEATHER_DAYS) {
            continue;
        }
        double temp = weather_adapter_number(weather_adapter_item(entry, "main"), "temp", 0);
        const cJSON *condition = cJSON_GetArrayItem(weather_adapter_item(entry, "weather"), 0);
        weather_kind_t kind =
            weather_adapter_kind((int)weather_adapter_number(condition, "id", 804));
        int hour = weather_adapter_minutes(dt, offset) / 60;

        if (!days[index].any) {
            days[index].any = true;
            days[index].max = days[index].min = temp;
            days[index].all_kind = kind;
        }
        days[index].max = fmax(days[index].max, temp);
        days[index].min = fmin(days[index].min, temp);
        if (kind > days[index].all_kind) {
            days[index].all_kind = kind;
        }
        if (hour >= WEATHER_ADAPTER_DAYTIME_FIRST && hour <= WEATHER_ADAPTER_DAYTIME_LAST) {
            if (!days[index].daytime || kind > days[index].daytime_kind) {
                days[index].daytime_kind = kind;
            }
            days[index].daytime = true;
        }
    }

    for (int i = 0; i < WEATHER_DAYS; i++) {
        weather->days[i].valid = days[i].any;
        weather->days[i].kind = days[i].daytime ? days[i].daytime_kind : days[i].all_kind;
        weather->days[i].max = (int8_t)lround(days[i].max);
        weather->days[i].min = (int8_t)lround(days[i].min);
    }

    // The next hours are the first entry
    double mm = weather_adapter_number(weather_adapter_item(first, "rain"), "3h", 0) +
                weather_adapter_number(weather_adapter_item(first, "snow"), "3h", 0);
    weather->rain_pct = (uint8_t)lround(weather_adapter_number(first, "pop", 0) * 100);
    weather->rain_mm10 = (uint16_t)lround(mm * 10);
    return true;
}

// ---- fetching ----

static esp_err_t weather_adapter_http_event(esp_http_client_event_t *event) {
    weather_adapter_body_t *body = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA) {
        size_t room = WEATHER_ADAPTER_BODY_MAX - body->length;
        size_t length = (size_t)event->data_len < room ? (size_t)event->data_len : room;
        memcpy(body->data + body->length, event->data, length);
        body->length += length;
    }
    return ESP_OK;
}

// One endpoint of the API, parsed. NULL when it failed.
static cJSON *weather_adapter_fetch_json(const char *endpoint, const char *query,
                                         weather_adapter_body_t *body) {
    char url[256];
    snprintf(url, sizeof(url), WEATHER_ADAPTER_URL "%s?%s", endpoint, query);
    body->length = 0;

    esp_http_client_config_t config = {
        .url = url,
        .event_handler = weather_adapter_http_event,
        .user_data = body,
        .timeout_ms = WEATHER_ADAPTER_TIMEOUT_MS,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return NULL;
    }
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err != ESP_OK || status != 200) {
        ESP_LOGW(TAG, "%s: %s, HTTP %d", endpoint, esp_err_to_name(err), status);
        return NULL;
    }

    cJSON *root = cJSON_ParseWithLength(body->data, body->length);
    if (root == NULL) {
        ESP_LOGW(TAG, "%s: no JSON in %u bytes", endpoint, (unsigned)body->length);
    }
    return root;
}

static void weather_adapter_fetch(bool current, bool forecast) {
    char query[160];
    xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
    bool configured = weather_adapter_key[0] && weather_adapter_lat[0] && weather_adapter_lon[0];
    snprintf(query, sizeof(query), "lat=%s&lon=%s&units=metric&lang=pl&appid=%s",
             weather_adapter_lat, weather_adapter_lon, weather_adapter_key);
    weather_t weather = weather_adapter_weather;
    xSemaphoreGive(weather_adapter_mutex);
    if (!configured) {
        ESP_LOGW(TAG, "Not configured: weather {\"key\":\"...\",\"lat\":\"...\",\"lon\":\"...\"}");
        return;
    }

    weather_adapter_body_t body = {
        .data = heap_caps_malloc_prefer(WEATHER_ADAPTER_BODY_MAX, 2, MALLOC_CAP_SPIRAM,
                                        MALLOC_CAP_INTERNAL),
    };
    if (body.data == NULL) {
        ESP_LOGE(TAG, "No memory for the response");
        return;
    }

    bool current_ok = false;
    bool forecast_ok = false;
    if (current) {
        cJSON *root = weather_adapter_fetch_json("weather", query, &body);
        current_ok = root && weather_adapter_parse_current(root, &weather);
        if (root && !current_ok) {
            ESP_LOGW(TAG, "weather: unexpected response");
        }
        cJSON_Delete(root);
        root = weather_adapter_fetch_json("air_pollution", query, &body);
        if (root && !weather_adapter_parse_air(root, &weather)) {
            ESP_LOGW(TAG, "air_pollution: unexpected response");
        }
        cJSON_Delete(root);
    }
    if (forecast) {
        cJSON *root = weather_adapter_fetch_json("forecast", query, &body);
        forecast_ok = root && weather_adapter_parse_forecast(root, time(NULL), &weather);
        if (root && !forecast_ok) {
            ESP_LOGW(TAG, "forecast: unexpected response");
        }
        cJSON_Delete(root);
    }
    free(body.data);

    if (!current_ok && !forecast_ok) {
        return;
    }
    weather.updated = time(NULL);
    uint32_t fetched_s = get_uptime_s();
    xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
    weather_adapter_weather = weather;
    if (current_ok) {
        weather_adapter_current_fetched_s = fetched_s;
    }
    if (forecast_ok) {
        weather_adapter_forecast_fetched_s = fetched_s;
    }
    xSemaphoreGive(weather_adapter_mutex);
    ESP_LOGI(TAG, "%s %d°C %s, next days %d/%d %d/%d %d/%d %d/%d %d/%d, air %u", weather.city,
             weather.temp, weather.text ? weather.text : "", weather.days[0].max,
             weather.days[0].min, weather.days[1].max, weather.days[1].min, weather.days[2].max,
             weather.days[2].min, weather.days[3].max, weather.days[3].min, weather.days[4].max,
             weather.days[4].min, weather.aqi);
}

// Fetches what is asked for, also what is asked for meanwhile, then ends
static void weather_adapter_fetch_task(void *arg) {
    (void)arg;
    for (;;) {
        xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
        bool current = weather_adapter_want_current;
        bool forecast = weather_adapter_want_forecast;
        weather_adapter_want_current = false;
        weather_adapter_want_forecast = false;
        if (!current && !forecast) {
            weather_adapter_task = NULL;
        }
        xSemaphoreGive(weather_adapter_mutex);
        if (!current && !forecast) {
            break;
        }
        weather_adapter_fetch(current, forecast);
    }
    vTaskDelete(NULL);
}

// Asks for the current weather with the air, the forecast or both, and starts the task unless it
// runs: one fetch at a time
static void weather_adapter_request(bool current, bool forecast) {
    if (!current && !forecast) {
        return;
    }
    xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
    if (weather_adapter_enabled) {
        weather_adapter_want_current |= current;
        weather_adapter_want_forecast |= forecast;
        if (weather_adapter_task == NULL &&
            xTaskCreate(weather_adapter_fetch_task, "weather", WEATHER_ADAPTER_TASK_STACK, NULL,
                        WEATHER_ADAPTER_TASK_PRIORITY, &weather_adapter_task) != pdPASS) {
            weather_adapter_task = NULL;
            ESP_LOGW(TAG, "No memory for the fetch, the next request starts it");
        }
    }
    xSemaphoreGive(weather_adapter_mutex);
}

static void weather_adapter_load(void) {
    nvs_handle_t nvs;
    if (nvs_open(WEATHER_ADAPTER_NVS, NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }
    size_t size = sizeof(weather_adapter_key);
    nvs_get_str(nvs, "key", weather_adapter_key, &size);
    size = sizeof(weather_adapter_lat);
    nvs_get_str(nvs, "lat", weather_adapter_lat, &size);
    size = sizeof(weather_adapter_lon);
    nvs_get_str(nvs, "lon", weather_adapter_lon, &size);
    nvs_close(nvs);
}

// A string, or for lat and lon a number too
static bool weather_adapter_setting(const cJSON *args, const char *name, char *value, size_t size) {
    const cJSON *item = weather_adapter_item(args, name);
    if (cJSON_IsString(item) && strlen(item->valuestring) < size) {
        strcpy(value, item->valuestring);
        return true;
    }
    if (cJSON_IsNumber(item)) {
        snprintf(value, size, "%.4f", item->valuedouble);
        return true;
    }
    return false;
}

// Stores the key, lat and lon that are given, then fetches
static void weather_adapter_cmnd(const char *args_json_str) {
    static const char *const names[] = {"key", "lat", "lon"};
    char *const values[] = {weather_adapter_key, weather_adapter_lat, weather_adapter_lon};
    const size_t sizes[] = {sizeof(weather_adapter_key), sizeof(weather_adapter_lat),
                            sizeof(weather_adapter_lon)};

    cJSON *args = cJSON_Parse(args_json_str ? args_json_str : "");
    nvs_handle_t nvs;
    if (cJSON_IsObject(args) && nvs_open(WEATHER_ADAPTER_NVS, NVS_READWRITE, &nvs) == ESP_OK) {
        for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
            char value[sizeof(weather_adapter_key)];
            if (!weather_adapter_setting(args, names[i], value, sizes[i])) {
                continue;
            }
            xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
            strcpy(values[i], value);
            xSemaphoreGive(weather_adapter_mutex);
            nvs_set_str(nvs, names[i], value);
        }
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    cJSON_Delete(args);
    weather_adapter_request(true, true);
}

bool weather_adapter_get(weather_t *weather) {
    if (weather_adapter_mutex == NULL) {
        return false;
    }
    xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
    *weather = weather_adapter_weather;
    xSemaphoreGive(weather_adapter_mutex);
    return weather->valid;
}

static esp_err_t weather_adapter_init(void) {
    if (weather_adapter_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    if (weather_adapter_mutex == NULL) {
        weather_adapter_mutex = xSemaphoreCreateMutex();
    }
    weather_adapter_load();
    weather_adapter_enabled = true;
    return ESP_OK;
}

static esp_err_t weather_adapter_shutdown(void) {
    if (!weather_adapter_enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    weather_adapter_enabled = false;
    xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
    weather_adapter_want_current = false;
    weather_adapter_want_forecast = false;
    xSemaphoreGive(weather_adapter_mutex);
    // A fetch under way ends within the timeouts of its requests, then its task deletes itself
    for (int i = 0; i < 3 * WEATHER_ADAPTER_TIMEOUT_MS / 100; i++) {
        xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
        bool running = weather_adapter_task != NULL;
        xSemaphoreGive(weather_adapter_mutex);
        if (!running) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return ESP_OK;
}

static void weather_adapter_on_event(EventBits_t bits) {
    if (bits & NETWORK_INTERNET_READY) {
        uint32_t uptime_s = get_uptime_s();
        xSemaphoreTake(weather_adapter_mutex, portMAX_DELAY);
        bool current =
            weather_adapter_current_fetched_s == 0 ||
            uptime_s - weather_adapter_current_fetched_s >= WEATHER_ADAPTER_CURRENT_EVERY_S;
        bool forecast =
            weather_adapter_forecast_fetched_s == 0 ||
            uptime_s - weather_adapter_forecast_fetched_s >= WEATHER_ADAPTER_FORECAST_EVERY_S;
        xSemaphoreGive(weather_adapter_mutex);
        weather_adapter_request(current, forecast);
    }
}

static void weather_adapter_on_interval(supervisor_interval_stage_t stage) {
    if (stage == SUPERVISOR_INTERVAL_10M) {
        weather_adapter_request(true, false);
    } else if (stage == SUPERVISOR_INTERVAL_2H) {
        weather_adapter_request(false, true);
    }
}

supervisor_platform_adapter_t weather_adapter = {
    .name = "weather",
    .init = weather_adapter_init,
    .shutdown = weather_adapter_shutdown,
    .on_event = weather_adapter_on_event,
    .on_interval = weather_adapter_on_interval,
    .cmnd_group =
        (const command_entry_t[]){{"weather", "Set the OpenWeatherMap key, lat and lon, then fetch",
                                   weather_adapter_cmnd},
                                  {NULL, NULL, NULL}},
};

SUPERVISOR_ADAPTER_REGISTER(weather_adapter)
