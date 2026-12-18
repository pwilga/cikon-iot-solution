#include <stdbool.h>
#include <stddef.h>

#include "ui_internal.h"

static const ui_skin_t ui_skin_dark = {
    .background = 0x101418,
    .card = 0x1B222A,
    .card_on = 0x262B33,
    .text = 0xFFFFFF,
    .muted = 0x9AA5B1,
    .accent = 0xFFB547,
    .track = 0x394554,
    .link_wifi = 0x5F9EA8,
    .link_ethernet = 0x6FAE84,
    .link_thread = 0xA98AD0,
    .sun = 0xFFB547,
    .cloud = 0xE3E9F0,
    .rain = 0x6BAEE8,
    .snow = 0xBFE0FF,
    .signal_good = 0x6FAE84,
    .signal_fair = 0xD9A866,
    .signal_poor = 0xCF8F86,
    .wind = 0x8AA4BE,
    .humidity = 0x6E9ED6,
    .pressure = 0x9D8BCF,
    .precipitation = 0x4FA8A3,
    .daylight = 0xD9A55A,
    .air = {0x9AA5B1, 0x6BB88A, 0xA3BF6A, 0xD9B45A, 0xD98E5F, 0xCC6B70},
};

const ui_skin_t *ui_skin = &ui_skin_dark;

ui_subjects_t ui_subjects;
static char ui_city_buf[32];
static char ui_wifi_ssid_buf[33];
static char ui_weather_text_buf[40];

lv_style_t ui_style_screen, ui_style_card, ui_style_tile, ui_style_tile_on, ui_style_tile_pressed,
    ui_style_forecast, ui_style_text, ui_style_bold, ui_style_clock, ui_style_temp, ui_style_muted,
    ui_style_track, ui_style_accent, ui_style_sheet, ui_style_input;
static lv_style_transition_dsc_t ui_tile_transition;

// ---- building blocks ----

lv_obj_t *ui_box(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

lv_obj_t *ui_label(lv_obj_t *parent, const lv_style_t *style) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_add_style(label, style, 0);
    return label;
}

lv_obj_t *ui_label_text(lv_obj_t *parent, const lv_style_t *style, const char *text) {
    lv_obj_t *label = ui_label(parent, style);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t *ui_label_right(lv_obj_t *parent, const lv_style_t *style) {
    lv_obj_t *label = ui_label(parent, style);
    lv_obj_set_width(label, lv_pct(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    return label;
}

lv_obj_t *ui_flex(lv_obj_t *parent, lv_flex_flow_t flow, lv_flex_align_t main_place,
                  lv_flex_align_t cross_place, int32_t gap) {
    lv_obj_t *obj = ui_box(parent);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(obj, flow);
    lv_obj_set_flex_align(obj, main_place, cross_place, cross_place);
    lv_obj_set_style_pad_row(obj, gap, 0);
    lv_obj_set_style_pad_column(obj, gap, 0);
    return obj;
}

// ---- styles and subjects ----

static void ui_styles_init(void) {
    static const lv_style_prop_t tile_props[] = {LV_STYLE_BG_COLOR, LV_STYLE_BORDER_COLOR,
                                                 LV_STYLE_TRANSFORM_SCALE_X,
                                                 LV_STYLE_TRANSFORM_SCALE_Y, LV_STYLE_PROP_INV};
    lv_style_transition_dsc_init(&ui_tile_transition, tile_props, lv_anim_path_ease_out, 150, 0,
                                 NULL);

    lv_style_init(&ui_style_screen);
    lv_style_set_bg_color(&ui_style_screen, lv_color_hex(ui_skin->background));
    lv_style_set_bg_opa(&ui_style_screen, LV_OPA_COVER);

    lv_style_init(&ui_style_card);
    lv_style_set_bg_color(&ui_style_card, lv_color_hex(ui_skin->card));
    lv_style_set_bg_opa(&ui_style_card, LV_OPA_COVER);
    lv_style_set_radius(&ui_style_card, 22);
    lv_style_set_pad_all(&ui_style_card, 12);

    // A button is a card with a border that lights up when the device is on
    lv_style_init(&ui_style_tile);
    lv_style_set_bg_color(&ui_style_tile, lv_color_hex(ui_skin->card));
    lv_style_set_bg_opa(&ui_style_tile, LV_OPA_COVER);
    lv_style_set_radius(&ui_style_tile, 22);
    lv_style_set_border_width(&ui_style_tile, 2);
    lv_style_set_border_color(&ui_style_tile, lv_color_hex(ui_skin->card));
    lv_style_set_transform_pivot_x(&ui_style_tile, lv_pct(50));
    lv_style_set_transform_pivot_y(&ui_style_tile, lv_pct(50));
    lv_style_set_transition(&ui_style_tile, &ui_tile_transition);

    lv_style_init(&ui_style_tile_on);
    lv_style_set_bg_color(&ui_style_tile_on, lv_color_hex(ui_skin->card_on));
    lv_style_set_border_color(&ui_style_tile_on, lv_color_hex(ui_skin->accent));

    lv_style_init(&ui_style_tile_pressed);
    lv_style_set_transform_scale(&ui_style_tile_pressed, 236);

    // No background, the tiles melt into the card
    lv_style_init(&ui_style_forecast);
    lv_style_set_pad_ver(&ui_style_forecast, 6);
    lv_style_set_pad_hor(&ui_style_forecast, 4);

    lv_style_init(&ui_style_text);
    lv_style_set_text_color(&ui_style_text, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_text, UI_FONT_TEXT);

    lv_style_init(&ui_style_bold);
    lv_style_set_text_color(&ui_style_bold, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_bold, UI_FONT_BOLD);

    lv_style_init(&ui_style_clock);
    lv_style_set_text_color(&ui_style_clock, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_clock, UI_FONT_CLOCK);

    lv_style_init(&ui_style_temp);
    lv_style_set_text_color(&ui_style_temp, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_temp, UI_FONT_TEMP);

    lv_style_init(&ui_style_muted);
    lv_style_set_text_color(&ui_style_muted, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_muted, UI_FONT_TEXT);

    lv_style_init(&ui_style_track);
    lv_style_set_bg_color(&ui_style_track, lv_color_hex(ui_skin->track));
    lv_style_set_bg_opa(&ui_style_track, LV_OPA_COVER);

    lv_style_init(&ui_style_accent);
    lv_style_set_bg_color(&ui_style_accent, lv_color_hex(ui_skin->accent));
    lv_style_set_bg_opa(&ui_style_accent, LV_OPA_COVER);

    lv_style_init(&ui_style_sheet);
    lv_style_set_bg_color(&ui_style_sheet, lv_color_hex(ui_skin->card));
    lv_style_set_bg_opa(&ui_style_sheet, LV_OPA_COVER);
    lv_style_set_radius(&ui_style_sheet, 28);
    lv_style_set_pad_all(&ui_style_sheet, 32);
    lv_style_set_shadow_width(&ui_style_sheet, 60);
    lv_style_set_shadow_color(&ui_style_sheet, lv_color_black());
    lv_style_set_shadow_opa(&ui_style_sheet, LV_OPA_50);

    lv_style_init(&ui_style_input);
    lv_style_set_bg_color(&ui_style_input, lv_color_hex(ui_skin->track));
    lv_style_set_bg_opa(&ui_style_input, LV_OPA_COVER);
    lv_style_set_text_color(&ui_style_input, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_input, UI_FONT_TEXT);
    lv_style_set_radius(&ui_style_input, 14);
    lv_style_set_border_width(&ui_style_input, 0);
    lv_style_set_pad_all(&ui_style_input, 14);
}

static void ui_subjects_init(void) {
    ui_subjects.hour = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.minute = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weekday = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.day = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.month = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.city = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    ui_subjects.net = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.wifi_ssid = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    ui_subjects.wifi_rssi = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_ready = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_kind = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.night = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_text = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    ui_subjects.temp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.feels = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.wind = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.wind_dir = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.humidity = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.pressure = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.rain = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.rain_mm = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.sunrise = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.sunset = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.aqi = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.pm25 = lv_subject_create(LV_SUBJECT_TYPE_INT);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        ui_subjects.forecast_kind[i] = lv_subject_create(LV_SUBJECT_TYPE_INT);
        ui_subjects.forecast_max[i] = lv_subject_create(LV_SUBJECT_TYPE_INT);
        ui_subjects.forecast_min[i] = lv_subject_create(LV_SUBJECT_TYPE_INT);
    }
    ui_subjects.lamp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.ceiling = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.strip = lv_subject_create(LV_SUBJECT_TYPE_INT);

    lv_subject_set_string_buffer_static(ui_subjects.city, ui_city_buf, NULL, sizeof(ui_city_buf));
    lv_subject_set_string_buffer_static(ui_subjects.wifi_ssid, ui_wifi_ssid_buf, NULL,
                                        sizeof(ui_wifi_ssid_buf));
    lv_subject_set_string_buffer_static(ui_subjects.weather_text, ui_weather_text_buf, NULL,
                                        sizeof(ui_weather_text_buf));

    // Nothing is known until the adapters feed the screen
    lv_subject_set_int(ui_subjects.hour, -1);
    lv_subject_set_int(ui_subjects.weekday, -1);
    lv_subject_set_int(ui_subjects.month, 0);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        lv_subject_set_int(ui_subjects.forecast_kind[i], UI_WEATHER_CLOUDY);
    }
}

// ---- the start ----

const ui_subjects_t *ui_create(void) {
    ui_styles_init();
    ui_subjects_init();
    ui_home_create();
    return &ui_subjects;
}
