#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "ui.h"

// What the files of cikon_ui share: the colors, the styles, the building blocks, the subjects and
// the generated assets. Each screen and part keeps the rest to itself.

// The sizes are for the 1024x600 panel
#define UI_PAD 24
#define UI_GAP 20

// Montserrat with the Polish letters, the clock and the temperature have only their digits
#define UI_FONT_TEXT (&ui_font_text)
#define UI_FONT_BOLD (&ui_font_bold)
#define UI_FONT_CLOCK (&ui_font_clock)
#define UI_FONT_TEMP (&ui_font_temp)
#define UI_FONT_CAPTION (&ui_font_caption)
#define UI_FONT_VALUE (&ui_font_value)

// Every color of the screen is here
typedef struct {
    uint32_t background, card, card_on, text, muted, accent, track;
    // The border of a button while its device is off
    uint32_t tile_edge;
    // A pastel for each button, the forecast's highest and lowest temperatures
    uint32_t lamp, ceiling, strip, day_max, day_min;
    uint32_t link_wifi, link_ethernet, link_thread;
    uint32_t sun, cloud, rain, snow;
    // The icons of the weather details, toned down to suit a dark and a light background
    uint32_t wind, humidity, pressure, precipitation, daylight;
    uint32_t air[6]; // by the air quality index, 0 is unknown
} ui_skin_t;

extern const ui_skin_t *ui_skin;
extern ui_subjects_t ui_subjects;

extern lv_style_t ui_style_screen, ui_style_card, ui_style_tile, ui_style_tile_on,
    ui_style_tile_pressed, ui_style_forecast, ui_style_text, ui_style_bold, ui_style_clock,
    ui_style_temp, ui_style_muted, ui_style_track, ui_style_accent, ui_style_sheet, ui_style_input,
    ui_style_caption, ui_style_value;

// ---- building blocks, ui.c ----

lv_obj_t *ui_box(lv_obj_t *parent);
lv_obj_t *ui_label(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *ui_label_text(lv_obj_t *parent, const lv_style_t *style, const char *text);
// As wide as the parent, a long text wraps and ends on the right
lv_obj_t *ui_label_right(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *ui_flex(lv_obj_t *parent, lv_flex_flow_t flow, lv_flex_align_t main_place,
                  lv_flex_align_t cross_place, int32_t gap);
// How many arcs of the Wi-Fi icon the signal lights, 1 to 4
int ui_wifi_level(int32_t rssi);

// ---- screens and their parts ----

// ui_page_home.c: the clock, the networks, the weather and the buttons
void ui_page_home_create(lv_obj_t *page);
// ui_page_device.c: the memory, the processor and the uplink
void ui_page_device_create(lv_obj_t *page);
// ui_card_weather.c: the weather card and the details card, side by side in `parent`
void ui_card_weather_create(lv_obj_t *parent);
// ui_sheet_strip.c: opens the sheet of the LED strip, the click of its button
void ui_sheet_strip_open_cb(lv_event_t *event);

// ---- assets, generated, in assets/ ----

// A8 images, drawn by tools/ui_icons/make_icons.py
extern const lv_image_dsc_t ui_icon_lamp;
extern const lv_image_dsc_t ui_icon_ceiling;
extern const lv_image_dsc_t ui_icon_strip;
extern const lv_image_dsc_t ui_icon_wifi_1;
extern const lv_image_dsc_t ui_icon_wifi_2;
extern const lv_image_dsc_t ui_icon_wifi_3;
extern const lv_image_dsc_t ui_icon_wifi_4;
extern const lv_image_dsc_t ui_icon_ethernet;
extern const lv_image_dsc_t ui_icon_thread;
extern const lv_image_dsc_t ui_icon_radio_wifi;
extern const lv_image_dsc_t ui_icon_radio_bluetooth;
extern const lv_image_dsc_t ui_icon_radio_mesh;
// The forecast icons are two layers, the one behind and the cloud over it
extern const lv_image_dsc_t ui_icon_wx_sun;
extern const lv_image_dsc_t ui_icon_wx_sun_peek;
extern const lv_image_dsc_t ui_icon_wx_cloud;
extern const lv_image_dsc_t ui_icon_wx_cloud_front;
extern const lv_image_dsc_t ui_icon_wx_cloud_high;
extern const lv_image_dsc_t ui_icon_wx_rain;
extern const lv_image_dsc_t ui_icon_wx_snow;
extern const lv_image_dsc_t ui_icon_wind;
extern const lv_image_dsc_t ui_icon_drop;
extern const lv_image_dsc_t ui_icon_gauge;
extern const lv_image_dsc_t ui_icon_umbrella;
extern const lv_image_dsc_t ui_icon_horizon;
extern const lv_image_dsc_t ui_icon_leaf;

// Montserrat with the Polish letters, drawn by tools/ui_fonts/make_fonts.py
extern const lv_font_t ui_font_text;
extern const lv_font_t ui_font_bold;
extern const lv_font_t ui_font_clock; // digits and the colon
extern const lv_font_t ui_font_temp;  // digits, the minus and the degree
extern const lv_font_t ui_font_caption;
extern const lv_font_t ui_font_value; // digits, capitals, the minus, the comma and the dot

#if LV_USE_LOTTIE
// Lottie JSON, made by tools/ui_icons/lottie_to_c.py
extern const char ui_lottie_clear_day[];
extern const size_t ui_lottie_clear_day_len;
extern const char ui_lottie_clear_night[];
extern const size_t ui_lottie_clear_night_len;
extern const char ui_lottie_partly_cloudy_day[];
extern const size_t ui_lottie_partly_cloudy_day_len;
extern const char ui_lottie_partly_cloudy_night[];
extern const size_t ui_lottie_partly_cloudy_night_len;
extern const char ui_lottie_overcast[];
extern const size_t ui_lottie_overcast_len;
extern const char ui_lottie_rain[];
extern const size_t ui_lottie_rain_len;
extern const char ui_lottie_snow[];
extern const size_t ui_lottie_snow_len;
#endif
