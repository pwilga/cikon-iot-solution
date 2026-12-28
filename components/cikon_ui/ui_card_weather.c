#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "ui_internal.h"

#define UI_WEATHER_W 620
#define UI_WEATHER_TEXT_W 300
#define UI_WEATHER_ANIM_SIZE 270
// The animation has empty margins, the card puts the top one above itself to make room for the
// forecast
#define UI_WEATHER_ANIM_TOP (-50)
#define UI_WEATHER_FORECAST_GAP 10
#define UI_WEATHER_ICON_W 56
#define UI_WEATHER_ICON_H 46
#define UI_WEATHER_TEXT_INSET 16
#define UI_WEATHER_TEXT_TOP 8
#define UI_WEATHER_TEXT_GAP 18

// ---- waiting for the weather ----

// The subject's value through `fmt`, only the unit until the first weather arrives
static void ui_card_weather_value_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    const char *fmt = lv_observer_get_user_data(observer);
    if (lv_subject_get_int(ui_subjects.weather_ready)) {
        lv_label_set_text_fmt(label, fmt, (int)lv_subject_get_int(lv_obj_get_user_data(label)));
        return;
    }
    char text[32];
    size_t length = 0;
    for (const char *c = fmt; *c && length < sizeof(text) - 1; c++) {
        if (c[0] == '%' && (c[1] == 'd' || c[1] == '%')) {
            if (c[1] == '%') {
                text[length++] = '%';
            }
            c++;
        } else if (*c != ' ' || (length > 0 && c[1] != '\0' && c[1] != '%')) {
            text[length++] = *c;
        }
    }
    text[length] = 0;
    lv_label_set_text(label, strcmp(text, "°") == 0 ? "" : text);
}

// Faint until the first weather arrives
static void ui_card_weather_dim_cb(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_set_style_opa(lv_observer_get_target_obj(observer),
                         lv_subject_get_int(subject) ? LV_OPA_COVER : LV_OPA_30, 0);
}

static void ui_card_weather_dim(lv_obj_t *obj) {
    lv_subject_add_observer_obj(ui_subjects.weather_ready, ui_card_weather_dim_cb, obj, NULL);
}

// Shown once the weather arrives, or only until then when the user data is set
static void ui_card_weather_ready_show_cb(lv_observer_t *observer, lv_subject_t *subject) {
    bool waiting = lv_observer_get_user_data(observer) != NULL;
    lv_obj_set_hidden(lv_observer_get_target_obj(observer),
                      (lv_subject_get_int(subject) != 0) == waiting);
}

static void ui_card_weather_show_when_ready(lv_obj_t *obj, bool waiting) {
    lv_subject_add_observer_obj(ui_subjects.weather_ready, ui_card_weather_ready_show_cb, obj,
                                waiting ? (void *)1 : NULL);
}

// The callback runs when the value or the weather_ready changes, the value is the user data
static void ui_card_weather_watch(lv_obj_t *obj, lv_subject_t *value, lv_observer_cb_t cb,
                                  const void *data) {
    lv_obj_set_user_data(obj, value);
    lv_subject_add_observer_obj(value, cb, obj, (void *)data);
    lv_subject_add_observer_obj(ui_subjects.weather_ready, cb, obj, (void *)data);
    ui_card_weather_dim(obj);
}

static void ui_card_weather_value(lv_obj_t *label, lv_subject_t *value, const char *fmt) {
    ui_card_weather_watch(label, value, ui_card_weather_value_cb, fmt);
}

static void ui_card_weather_text_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_label_set_text(lv_observer_get_target_obj(observer),
                      lv_subject_get_int(ui_subjects.weather_ready)
                          ? lv_subject_get_string(ui_subjects.weather_text)
                          : "Czekam na pogodę");
}

// ---- the animation ----

#if LV_USE_LOTTIE
static void *ui_card_weather_anim_buffer;
static const char *ui_card_weather_anim_data;

// The animation of the weather now, by day or by night. The rain, the snow and the overcast sky
// have no moon or sun, they look the same at night.
static void ui_card_weather_anim_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *holder = lv_observer_get_target_obj(observer);
    bool night = lv_subject_get_int(ui_subjects.night) != 0;
    const char *data;
    size_t length;
    switch (lv_subject_get_int(ui_subjects.weather_kind)) {
    case UI_WEATHER_CLEAR:
        data = night ? ui_lottie_clear_night : ui_lottie_clear_day;
        length = night ? ui_lottie_clear_night_len : ui_lottie_clear_day_len;
        break;
    case UI_WEATHER_CLOUDY:
        data = ui_lottie_overcast;
        length = ui_lottie_overcast_len;
        break;
    case UI_WEATHER_RAIN:
        data = ui_lottie_rain;
        length = ui_lottie_rain_len;
        break;
    case UI_WEATHER_SNOW:
        data = ui_lottie_snow;
        length = ui_lottie_snow_len;
        break;
    default:
        data = night ? ui_lottie_partly_cloudy_night : ui_lottie_partly_cloudy_day;
        length = night ? ui_lottie_partly_cloudy_night_len : ui_lottie_partly_cloudy_day_len;
        break;
    }
    // Loading the same animation again would restart it
    if (data == ui_card_weather_anim_data) {
        return;
    }
    // ThorVG loads one picture per Lottie object, a new animation needs a new object
    ui_card_weather_anim_data = data;
    lv_obj_clean(holder);
    lv_obj_t *icon = lv_lottie_create(holder);
    lv_lottie_set_buffer(icon, UI_WEATHER_ANIM_SIZE, UI_WEATHER_ANIM_SIZE,
                         ui_card_weather_anim_buffer);
    lv_lottie_set_src_data(icon, data, length);
}
#endif

static void ui_card_weather_icon_create(lv_obj_t *parent) {
#if LV_USE_LOTTIE
    ui_card_weather_anim_buffer =
        lv_malloc((size_t)UI_WEATHER_ANIM_SIZE * UI_WEATHER_ANIM_SIZE * 4);
    if (ui_card_weather_anim_buffer == NULL) {
        return;
    }
    lv_obj_t *holder = ui_box(parent);
    lv_obj_set_size(holder, UI_WEATHER_ANIM_SIZE, UI_WEATHER_ANIM_SIZE);
    lv_obj_align(holder, LV_ALIGN_TOP_LEFT, 0, UI_WEATHER_ANIM_TOP);
    lv_subject_add_observer_obj(ui_subjects.weather_kind, ui_card_weather_anim_cb, holder, NULL);
    lv_subject_add_observer_obj(ui_subjects.night, ui_card_weather_anim_cb, holder, NULL);
    ui_card_weather_show_when_ready(holder, false);
#else
    (void)parent;
#endif
}

// ---- the details ----

// A cell of the details card: the icon over the values. Returns the row the values go into, the
// icon goes to `icon` when it is not NULL.
static lv_obj_t *ui_card_weather_detail(lv_obj_t *grid, int col, int row,
                                        const lv_image_dsc_t *symbol, uint32_t color,
                                        lv_obj_t **icon) {
    lv_obj_t *cell =
        ui_flex(grid, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 6);
    lv_obj_set_grid_cell(cell, LV_GRID_ALIGN_CENTER, col, 1, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_t *image = lv_image_create(cell);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    ui_card_weather_dim(image);
    if (icon) {
        *icon = image;
    }
    return ui_flex(cell, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 8);
}

// The arrow points where the wind blows, the subject is where it comes from
static void ui_card_weather_wind_arrow_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t degrees = (lv_subject_get_int(subject) % 360 + 540) % 360;
    lv_image_set_rotation(lv_observer_get_target_obj(observer), degrees * 10);
}

static void ui_card_weather_rain_mm_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    if (!lv_subject_get_int(ui_subjects.weather_ready)) {
        lv_label_set_text(label, "mm");
        return;
    }
    int32_t tenths = lv_subject_get_int(lv_obj_get_user_data(label));
    lv_label_set_text_fmt(lv_observer_get_target_obj(observer), "%d,%d mm", (int)(tenths / 10),
                          (int)(tenths % 10));
}

// Minutes after midnight as a time of day
static void ui_card_weather_time_of_day_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    if (!lv_subject_get_int(ui_subjects.weather_ready)) {
        lv_label_set_text(label, "");
        return;
    }
    int32_t minutes = lv_subject_get_int(lv_obj_get_user_data(label));
    lv_label_set_text_fmt(lv_observer_get_target_obj(observer), "%02d:%02d", (int)(minutes / 60),
                          (int)(minutes % 60));
}

// The color of the leaf tells the air quality
static void ui_card_weather_aqi_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t aqi = lv_subject_get_int(subject);
    lv_obj_set_style_image_recolor(lv_observer_get_target_obj(observer),
                                   lv_color_hex(ui_skin->air[aqi < 1 || aqi > 5 ? 0 : aqi]), 0);
}

// ---- the forecast ----

// A layer of the forecast icon, invisible when the kind does not have it
static void ui_card_weather_forecast_layer(lv_obj_t *layer, const lv_image_dsc_t *image,
                                           uint32_t color) {
    if (image == NULL) {
        lv_obj_set_style_opa(layer, LV_OPA_TRANSP, 0);
        return;
    }
    lv_obj_set_style_opa(layer, LV_OPA_COVER, 0);
    lv_image_set_src(layer, image);
    lv_obj_set_style_image_recolor(layer, lv_color_hex(color), 0);
}

// The sun, the rain or the snow behind and the cloud over it
static void ui_card_weather_forecast_icon_cb(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *icon = lv_observer_get_target_obj(observer);
    const lv_image_dsc_t *back = NULL;
    const lv_image_dsc_t *front = NULL;
    uint32_t back_color = 0;
    switch (lv_subject_get_int(subject)) {
    case UI_WEATHER_CLEAR:
        back = &ui_icon_wx_sun;
        back_color = ui_skin->sun;
        break;
    case UI_WEATHER_PARTLY:
        back = &ui_icon_wx_sun_peek;
        back_color = ui_skin->sun;
        front = &ui_icon_wx_cloud_front;
        break;
    case UI_WEATHER_CLOUDY:
        front = &ui_icon_wx_cloud;
        break;
    case UI_WEATHER_RAIN:
        back = &ui_icon_wx_rain;
        back_color = ui_skin->rain;
        front = &ui_icon_wx_cloud_high;
        break;
    case UI_WEATHER_SNOW:
        back = &ui_icon_wx_snow;
        back_color = ui_skin->snow;
        front = &ui_icon_wx_cloud_high;
        break;
    default:
        break;
    }
    ui_card_weather_forecast_layer(lv_obj_get_child(icon, 0), back, back_color);
    ui_card_weather_forecast_layer(lv_obj_get_child(icon, 1), front, ui_skin->cloud);
}

// The weekday of today, 0 is Sunday like tm_wday, -1 until the time is known
static lv_subject_t *ui_card_weather_weekday;

// The tile of day number `user data` after today is named from the weekday of today
static void ui_card_weather_forecast_day_cb(lv_observer_t *observer, lv_subject_t *subject) {
    static const char *const names[] = {"Nie", "Pon", "Wto", "Śro", "Czw", "Pią", "Sob"};
    int32_t weekday = lv_subject_get_int(subject);
    int after = (int)(intptr_t)lv_observer_get_user_data(observer);
    lv_label_set_text(lv_observer_get_target_obj(observer),
                      weekday < 0 || weekday > 6 ? "" : names[(weekday + 1 + after) % 7]);
}

// One row of tiles: the day, the icon and the highest and the lowest temperature
static void ui_card_weather_forecast_create(lv_obj_t *parent) {
    ui_card_weather_weekday = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ui_card_weather_weekday, -1);

    lv_obj_t *row = ui_box(parent);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, UI_WEATHER_FORECAST_GAP, 0);
    lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, 0);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        lv_obj_t *tile =
            ui_flex(row, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 0);
        lv_obj_add_style(tile, &ui_style_forecast, 0);
        lv_obj_set_size(tile, 0, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(tile, 1);

        lv_obj_t *day = ui_label(tile, &ui_style_muted);
        lv_subject_add_observer_obj(ui_card_weather_weekday, ui_card_weather_forecast_day_cb, day,
                                    (void *)(intptr_t)i);

        lv_obj_t *icon = ui_box(tile);
        lv_obj_set_size(icon, UI_WEATHER_ICON_W, UI_WEATHER_ICON_H);
        for (int layer = 0; layer < 2; layer++) {
            lv_obj_set_style_image_recolor_opa(lv_image_create(icon), LV_OPA_COVER, 0);
        }
        lv_subject_add_observer_obj(ui_subjects.forecast_kind[i], ui_card_weather_forecast_icon_cb,
                                    icon, NULL);
        ui_card_weather_dim(icon);

        lv_obj_t *temps =
            ui_flex(tile, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 8);
        // The highest warm, the lowest cool
        lv_obj_t *max = ui_label(temps, &ui_style_bold);
        lv_obj_set_style_text_color(max, lv_color_hex(ui_skin->day_max), 0);
        ui_card_weather_value(max, ui_subjects.forecast_max[i], "%d°");
        lv_obj_t *min = ui_label(temps, &ui_style_muted);
        lv_obj_set_style_text_color(min, lv_color_hex(ui_skin->day_min), 0);
        ui_card_weather_value(min, ui_subjects.forecast_min[i], "%d°");
    }
}

void ui_card_weather_time_set(const struct tm *local) {
    lv_subject_set_int(ui_card_weather_weekday, local->tm_wday);
}

// ---- the cards ----

void ui_card_weather_create(lv_obj_t *parent) {
    static const int32_t cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t rows[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_FR(1),
                                   LV_GRID_TEMPLATE_LAST};

    // The animation and the texts are at the top, the forecast under them
    lv_obj_t *current = ui_box(parent);
    lv_obj_add_style(current, &ui_style_card, 0);
    lv_obj_set_size(current, UI_WEATHER_W, lv_pct(100));
    ui_card_weather_icon_create(current);
    lv_obj_t *spinner = lv_spinner_create(current);
    lv_obj_set_size(spinner, 96, 96);
    lv_obj_align(spinner, LV_ALIGN_TOP_LEFT, 70, 70);
    lv_obj_set_style_arc_width(spinner, 6, LV_PART_MAIN);
    lv_obj_set_style_arc_width(spinner, 6, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(ui_skin->track), LV_PART_MAIN);
    lv_obj_set_style_arc_color(spinner, lv_color_hex(ui_skin->muted), LV_PART_INDICATOR);
    ui_card_weather_show_when_ready(spinner, true);

    lv_obj_t *now =
        ui_flex(current, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 0);
    lv_obj_set_width(now, UI_WEATHER_TEXT_W);
    lv_obj_align(now, LV_ALIGN_TOP_RIGHT, -UI_WEATHER_TEXT_INSET, UI_WEATHER_TEXT_TOP);
    lv_obj_t *temp = ui_label_right(now, &ui_style_temp);
    ui_card_weather_value(temp, ui_subjects.temp, "%d°");
    ui_card_weather_show_when_ready(temp, false);
    lv_obj_t *text = ui_label_right(now, &ui_style_text);
    lv_subject_add_observer_obj(ui_subjects.weather_text, ui_card_weather_text_cb, text, NULL);
    lv_subject_add_observer_obj(ui_subjects.weather_ready, ui_card_weather_text_cb, text, NULL);
    lv_obj_set_style_margin_top(text, UI_WEATHER_TEXT_GAP, 0);
    ui_card_weather_value(ui_label_right(now, &ui_style_muted), ui_subjects.feels,
                          "Odczuwalna %d°");
    ui_card_weather_forecast_create(current);

    lv_obj_t *details = ui_box(parent);
    lv_obj_add_style(details, &ui_style_card, 0);
    lv_obj_set_size(details, 0, lv_pct(100));
    lv_obj_set_flex_grow(details, 1);
    lv_obj_set_grid_dsc_array(details, cols, rows);

    lv_obj_t *icon;
    lv_obj_t *wind = ui_card_weather_detail(details, 0, 0, &ui_icon_wind, ui_skin->wind, &icon);
    lv_subject_add_observer_obj(ui_subjects.wind_dir, ui_card_weather_wind_arrow_cb, icon, NULL);
    ui_card_weather_value(ui_label(wind, &ui_style_text), ui_subjects.wind, "%d km/h");

    lv_obj_t *humidity =
        ui_card_weather_detail(details, 1, 0, &ui_icon_drop, ui_skin->humidity, NULL);
    ui_card_weather_value(ui_label(humidity, &ui_style_text), ui_subjects.humidity, "%d%%");

    lv_obj_t *pressure =
        ui_card_weather_detail(details, 0, 1, &ui_icon_gauge, ui_skin->pressure, NULL);
    ui_card_weather_value(ui_label(pressure, &ui_style_text), ui_subjects.pressure, "%d hPa");

    lv_obj_t *rain =
        ui_card_weather_detail(details, 1, 1, &ui_icon_umbrella, ui_skin->precipitation, NULL);
    ui_card_weather_value(ui_label(rain, &ui_style_text), ui_subjects.rain, "%d%%");
    ui_card_weather_watch(ui_label(rain, &ui_style_muted), ui_subjects.rain_mm,
                          ui_card_weather_rain_mm_cb, NULL);

    lv_obj_t *sun =
        ui_card_weather_detail(details, 0, 2, &ui_icon_horizon, ui_skin->daylight, NULL);
    ui_card_weather_watch(ui_label(sun, &ui_style_text), ui_subjects.sunrise,
                          ui_card_weather_time_of_day_cb, NULL);
    ui_card_weather_watch(ui_label(sun, &ui_style_muted), ui_subjects.sunset,
                          ui_card_weather_time_of_day_cb, NULL);

    lv_obj_t *air = ui_card_weather_detail(details, 1, 2, &ui_icon_leaf, ui_skin->air[0], &icon);
    lv_subject_add_observer_obj(ui_subjects.aqi, ui_card_weather_aqi_cb, icon, NULL);
    ui_card_weather_value(ui_label(air, &ui_style_text), ui_subjects.pm25, "PM2.5 %d");
}
