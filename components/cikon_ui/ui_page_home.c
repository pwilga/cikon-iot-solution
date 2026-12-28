#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "ui_internal.h"

#define UI_HOME_TILE 120
#define UI_PAGE_HOME_CLOCK_TEXT_SIZE 6 // "23:59" with the ending zero

// The symbol of a button while its device is off
static lv_style_t ui_page_home_style_off;
// The clock and the date, empty until the time is known
static lv_subject_t *ui_page_home_clock;
static lv_subject_t *ui_page_home_date;

// ---- the clock ----

void ui_page_home_date_text(char *buf, size_t len, const struct tm *local) {
    static const char *const weekdays[] = {"Niedziela", "Poniedziałek", "Wtorek", "Środa",
                                           "Czwartek",  "Piątek",       "Sobota"};
    static const char *const months[] = {"stycznia", "lutego",       "marca",     "kwietnia",
                                         "maja",     "czerwca",      "lipca",     "sierpnia",
                                         "września", "października", "listopada", "grudnia"};
    snprintf(buf, len, "%s, %d %s", weekdays[local->tm_wday], local->tm_mday,
             months[local->tm_mon]);
}

void ui_page_home_time_set(const struct tm *local) {
    char clock[UI_PAGE_HOME_CLOCK_TEXT_SIZE];
    char date[UI_PAGE_HOME_DATE_TEXT_SIZE];
    snprintf(clock, sizeof(clock), "%02d:%02d", local->tm_hour, local->tm_min);
    ui_page_home_date_text(date, sizeof(date), local);
    ui_string_subject_set(ui_page_home_clock, clock);
    ui_string_subject_set(ui_page_home_date, date);
}

// ---- networks ----

// The icon of a link in its color, shown while its subject is 1
static lv_obj_t *ui_page_home_net_item(lv_obj_t *box, const lv_image_dsc_t *symbol, uint32_t color,
                                       lv_subject_t *shown) {
    lv_obj_t *image = lv_image_create(box);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_bind_bool(image, shown, ui_obj_set_shown);
    return image;
}

// The crossed out icon of the uplink while it is down, dimmed
static void ui_page_home_net_off(lv_obj_t *box, const lv_image_dsc_t *symbol, lv_subject_t *shown) {
    lv_obj_set_style_image_opa(ui_page_home_net_item(box, symbol, ui_skin->muted, shown), 115, 0);
}

// The arcs the signal reaches. The signal moves by a dB or two all the time, the image is set
// again only for a new level
static void ui_page_home_wifi_level_set(lv_obj_t *image, int32_t rssi) {
    static const lv_image_dsc_t *const levels[] = {&ui_icon_wifi_1, &ui_icon_wifi_2,
                                                   &ui_icon_wifi_3, &ui_icon_wifi_4};
    const lv_image_dsc_t *src = levels[ui_wifi_level(rssi) - 1];
    if (lv_image_get_src(image) != src) {
        lv_image_set_src(image, src);
    }
}

// The whole icon dark, the arcs the signal reaches lit over it
static void ui_page_home_net_wifi(lv_obj_t *box) {
    lv_obj_t *icon = ui_box(box);
    lv_obj_set_size(icon, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_bind_bool(icon, ui_subjects.net_wifi, ui_obj_set_shown);

    lv_obj_t *dark = lv_image_create(icon);
    lv_image_set_src(dark, &ui_icon_wifi_4);
    lv_obj_set_style_image_recolor(dark, lv_color_hex(ui_skin->track), 0);
    lv_obj_set_style_image_recolor_opa(dark, LV_OPA_COVER, 0);
    lv_obj_align(dark, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *lit = lv_image_create(icon);
    lv_obj_set_style_image_recolor(lit, lv_color_hex(ui_skin->link_wifi), 0);
    lv_obj_set_style_image_recolor_opa(lit, LV_OPA_COVER, 0);
    lv_obj_align(lit, LV_ALIGN_CENTER, 0, 0);
    lv_obj_bind_int(lit, ui_subjects.wifi_rssi, ui_page_home_wifi_level_set);
}

// In their order on the bar, each shown by its subject. A round icon flush with the rounded corner
// of the card below looks past it, the last one stands a little in
static void ui_page_home_net_create(lv_obj_t *box) {
    lv_obj_set_style_pad_right(box, 4, 0);
    lv_obj_t *none = ui_label_text(box, &ui_style_muted, "Brak sieci");
    lv_obj_bind_bool(none, ui_subjects.net_none, ui_obj_set_shown);
    ui_page_home_net_wifi(box);
    ui_page_home_net_off(box, &ui_icon_wifi_off, ui_subjects.net_wifi_down);
    ui_page_home_net_item(box, &ui_icon_ethernet, ui_skin->link_ethernet, ui_subjects.net_ethernet);
    ui_page_home_net_off(box, &ui_icon_ethernet_off, ui_subjects.net_ethernet_down);
    ui_page_home_net_item(box, &ui_icon_thread, ui_skin->link_thread, ui_subjects.net_thread);
    ui_page_home_net_off(box, &ui_icon_thread_off, ui_subjects.net_thread_down);
}

// ---- buttons ----

// The button follows its subject, its pastel symbol is dimmed while the device is off
static lv_obj_t *ui_page_home_tile_create(lv_obj_t *parent, const lv_image_dsc_t *symbol,
                                          lv_subject_t *subject, uint32_t pastel) {
    lv_obj_t *tile = ui_box(parent);
    lv_obj_set_size(tile, UI_HOME_TILE, UI_HOME_TILE);
    lv_obj_add_style(tile, &ui_style_tile, 0);
    lv_obj_add_style(tile, &ui_style_tile_on, LV_STATE_CHECKED);
    lv_obj_add_style(tile, &ui_style_tile_pressed, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(tile, lv_color_hex(pastel), LV_STATE_CHECKED);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *image = lv_image_create(tile);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor(image, lv_color_hex(pastel), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);

    lv_obj_bind_checked(tile, subject);
    lv_obj_bind_style(image, &ui_page_home_style_off, 0, subject, 0);
    return tile;
}

// A lamp switches on a click, the click sets its subject
static void ui_page_home_tile_switch_create(lv_obj_t *parent, const lv_image_dsc_t *symbol,
                                            lv_subject_t *subject, uint32_t pastel) {
    lv_obj_set_checkable(ui_page_home_tile_create(parent, symbol, subject, pastel), true);
}

// ---- the screen ----

void ui_page_home_create(lv_obj_t *page) {
    lv_style_init(&ui_page_home_style_off);
    lv_style_set_image_opa(&ui_page_home_style_off, LV_OPA_80);

    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(page, UI_PAD, 0);
    lv_obj_set_style_pad_row(page, UI_GAP, 0);

    // The clock and the date on the left, the networks on the right
    lv_obj_t *bar = ui_box(page);
    lv_obj_set_size(bar, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *when = ui_flex(bar, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    ui_page_home_clock = ui_string_subject(UI_PAGE_HOME_CLOCK_TEXT_SIZE);
    ui_page_home_date = ui_string_subject(UI_PAGE_HOME_DATE_TEXT_SIZE);
    lv_label_bind_text(ui_label(when, &ui_style_clock), ui_page_home_clock, NULL);
    lv_label_bind_text(ui_label(when, &ui_style_muted), ui_page_home_date, NULL);

    ui_page_home_net_create(
        ui_flex(bar, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 28));

    // The weather takes what the buttons leave
    lv_obj_t *weather = ui_box(page);
    lv_obj_set_size(weather, lv_pct(100), 0);
    lv_obj_set_flex_grow(weather, 1);
    lv_obj_set_flex_flow(weather, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(weather, UI_GAP, 0);
    ui_card_weather_create(weather);

    // Two lamps and the LED strip, which opens its sheet
    lv_obj_t *tiles = ui_box(page);
    lv_obj_set_size(tiles, lv_pct(100), UI_HOME_TILE);
    lv_obj_set_flex_flow(tiles, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tiles, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tiles, UI_PAD, 0);
    ui_page_home_tile_switch_create(tiles, &ui_icon_lamp, ui_subjects.lamp, ui_skin->lamp);
    ui_page_home_tile_switch_create(tiles, &ui_icon_ceiling, ui_subjects.ceiling, ui_skin->ceiling);
    lv_obj_t *strip =
        ui_page_home_tile_create(tiles, &ui_icon_strip, ui_subjects.strip, ui_skin->strip);
    lv_obj_add_event_cb(strip, ui_sheet_strip_open_cb, LV_EVENT_CLICKED, NULL);
}
