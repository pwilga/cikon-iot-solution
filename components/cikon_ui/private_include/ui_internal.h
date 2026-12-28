#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "ui.h"

// What the files of cikon_ui share: the colors, the styles, the building blocks, the subjects and
// the generated assets. Each screen and part keeps the rest to itself.

// The sizes are for the 1024x600 panel
#define UI_PAD 24
#define UI_GAP 20

// The fonts are a type scale, Montserrat with the Polish letters. The name says the role of the
// text and its step within the role, from the largest: l, m, s.
//   display  large numbers, only the signs they need
//   title    headings
//   body     running text and values
//   label    captions and the names of things
#define UI_FONT_DISPLAY_L (&ui_font_display_l)
#define UI_FONT_DISPLAY_M (&ui_font_display_m)
#define UI_FONT_DISPLAY_S (&ui_font_display_s)
#define UI_FONT_TITLE (&ui_font_title)
#define UI_FONT_BODY_L (&ui_font_body_l)
#define UI_FONT_BODY_M (&ui_font_body_m)
#define UI_FONT_BODY_S (&ui_font_body_s)
#define UI_FONT_LABEL_L (&ui_font_label_l)
#define UI_FONT_LABEL_S (&ui_font_label_s)

// Every color of the screen is here
typedef struct {
    uint32_t background, card, card_on, text, muted, accent, track;
    // A count of errors while there are any
    uint32_t bad;
    // The border of a button while its device is off
    uint32_t tile_edge;
    // A pastel for each button, the forecast's highest and lowest temperatures
    uint32_t lamp, ceiling, strip, day_max, day_min;
    uint32_t link_wifi, link_ethernet, link_thread, link_internet;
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
    ui_style_caption, ui_style_value, ui_style_body_m, ui_style_body_s, ui_style_label_s,
    ui_style_label_l;

// ---- building blocks, ui.c ----

lv_obj_t *ui_box(lv_obj_t *parent);
lv_obj_t *ui_label(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *ui_label_text(lv_obj_t *parent, const lv_style_t *style, const char *text);
// As wide as the parent, a long text wraps and ends on the right
lv_obj_t *ui_label_right(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *ui_flex(lv_obj_t *parent, lv_flex_flow_t flow, lv_flex_align_t main_place,
                  lv_flex_align_t cross_place, int32_t gap);
// The opposite of lv_obj_set_hidden, for lv_obj_bind_bool: shown while the subject is not 0
void ui_obj_set_shown(lv_obj_t *obj, bool shown);
// How many arcs of the Wi-Fi icon the signal lights, 1 to 4
int ui_wifi_level(int32_t rssi);
// A string subject for texts up to `size` bytes with the ending zero, empty at first
lv_subject_t *ui_string_subject(size_t size);
// A string subject notifies on every set, so it is set only when the text changes
void ui_string_subject_set(lv_subject_t *subject, const char *text);

// ---- screens and their parts ----

// ui_page_home.c: the clock, the networks, the weather and the buttons
void ui_page_home_create(lv_obj_t *page);
void ui_page_home_time_set(const struct tm *local);
// The date in words, "Poniedziałek, 30 października" is the longest, the size with the ending zero
#define UI_PAGE_HOME_DATE_TEXT_SIZE 32
void ui_page_home_date_text(char *buf, size_t len, const struct tm *local);
// ui_page_device.c: the memory, the processor and the uplink
void ui_page_device_create(lv_obj_t *page);
// ui_page_thread.c: the Thread network
void ui_page_thread_create(lv_obj_t *page);
// ui_card_weather.c: the weather card and the details card, side by side in `parent`
void ui_card_weather_create(lv_obj_t *parent);
void ui_card_weather_time_set(const struct tm *local);
// ui_sheet_strip.c: opens the sheet of the LED strip, the click of its button
void ui_sheet_strip_open_cb(lv_event_t *event);
// ui_dialog_thread.c: opens the question before leaving the Thread network, the click of its pill
void ui_dialog_thread_open_cb(lv_event_t *event);
// ui_screen_saver.c: the large clock over everything while the screen is not touched
void ui_screen_saver_create(void);
void ui_screen_saver_time_set(const struct tm *local);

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
extern const lv_image_dsc_t ui_icon_wifi_off; // crossed out: the link is down
extern const lv_image_dsc_t ui_icon_ethernet_off;
extern const lv_image_dsc_t ui_icon_thread_off;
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
// The stops on the way from Thread to the internet
extern const lv_image_dsc_t ui_icon_node_device;
extern const lv_image_dsc_t ui_icon_node_mesh;
extern const lv_image_dsc_t ui_icon_node_router;
extern const lv_image_dsc_t ui_icon_node_border_router;
extern const lv_image_dsc_t ui_icon_node_ethernet;
extern const lv_image_dsc_t ui_icon_node_wifi;
extern const lv_image_dsc_t ui_icon_node_ethernet_off;
extern const lv_image_dsc_t ui_icon_node_wifi_off;
extern const lv_image_dsc_t ui_icon_node_internet;

// Montserrat with the Polish letters, drawn by tools/ui_fonts/make_fonts.py
extern const lv_font_t ui_font_display_l; // digits, the minus and the degree
extern const lv_font_t ui_font_display_m; // digits and the colon
extern const lv_font_t ui_font_display_s; // digits, capitals, the minus, the comma and the dot
extern const lv_font_t ui_font_title;
extern const lv_font_t ui_font_body_l;
extern const lv_font_t ui_font_body_m;
extern const lv_font_t ui_font_body_s;
extern const lv_font_t ui_font_label_l;
extern const lv_font_t ui_font_label_s;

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
