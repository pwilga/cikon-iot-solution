#include <stdbool.h>
#include <stddef.h>

#include "ui_internal.h"

#define UI_HOME_TILE 120

static lv_obj_t *ui_home_net_box;

// ---- the clock ----

static void ui_home_clock_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    if (lv_subject_get_int(ui_subjects.hour) < 0) {
        lv_label_set_text(lv_observer_get_target_obj(observer), "");
        return;
    }
    lv_label_set_text_fmt(lv_observer_get_target_obj(observer), "%02d:%02d",
                          (int)lv_subject_get_int(ui_subjects.hour),
                          (int)lv_subject_get_int(ui_subjects.minute));
}

static void ui_home_date_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    static const char *const weekdays[] = {"Niedziela", "Poniedziałek", "Wtorek", "Środa",
                                           "Czwartek",  "Piątek",       "Sobota"};
    static const char *const months[] = {"stycznia", "lutego",       "marca",     "kwietnia",
                                         "maja",     "czerwca",      "lipca",     "sierpnia",
                                         "września", "października", "listopada", "grudnia"};
    (void)subject;
    int32_t weekday = lv_subject_get_int(ui_subjects.weekday);
    int32_t month = lv_subject_get_int(ui_subjects.month);
    if (weekday < 0 || weekday > 6 || month < 1 || month > 12) {
        lv_label_set_text(lv_observer_get_target_obj(observer), "");
        return;
    }
    lv_label_set_text_fmt(lv_observer_get_target_obj(observer), "%s, %d %s", weekdays[weekday],
                          (int)lv_subject_get_int(ui_subjects.day), months[month - 1]);
}

// ---- networks ----

// Icon in the color of the link, then its name, like the web dashboard
static lv_obj_t *ui_home_net_item(const lv_image_dsc_t *symbol, uint32_t color) {
    lv_obj_t *item =
        ui_flex(ui_home_net_box, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
    lv_obj_t *image = lv_image_create(item);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    return item;
}

// Four bars, the first `level` of them lit in the color of the signal
static void ui_home_net_bars(lv_obj_t *parent, int level) {
    static const int32_t heights[] = {8, 13, 18, 22};
    uint32_t lit = level >= 3 ? ui_skin->signal_good
                              : (level == 2 ? ui_skin->signal_fair : ui_skin->signal_poor);
    lv_obj_t *bars = ui_flex(parent, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 3);
    for (int i = 0; i < 4; i++) {
        lv_obj_t *bar = ui_box(bars);
        lv_obj_set_size(bar, 7, heights[i]);
        lv_obj_set_style_radius(bar, 2, 0);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(i < level ? lit : ui_skin->track), 0);
    }
}

static void ui_home_net_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    int32_t net = lv_subject_get_int(ui_subjects.net);
    int32_t rssi = lv_subject_get_int(ui_subjects.wifi_rssi);
    lv_obj_clean(ui_home_net_box);
    if (net == 0) {
        ui_label_text(ui_home_net_box, &ui_style_muted, "Brak sieci");
    }
    if (net & UI_NET_WIFI) {
        lv_obj_t *item = ui_home_net_item(&ui_icon_wifi, ui_skin->link_wifi);
        lv_obj_t *ssid = ui_label(item, &ui_style_muted);
        lv_label_set_text(ssid, lv_subject_get_string(ui_subjects.wifi_ssid));
        ui_home_net_bars(item, rssi >= -55 ? 4 : (rssi >= -67 ? 3 : (rssi >= -78 ? 2 : 1)));
        lv_label_set_text_fmt(ui_label(item, &ui_style_bold), "%d dBm", (int)rssi);
    }
    if (net & UI_NET_ETHERNET) {
        lv_obj_t *item = ui_home_net_item(&ui_icon_ethernet, ui_skin->link_ethernet);
        ui_label_text(item, &ui_style_bold, "Ethernet");
    }
    if (net & UI_NET_THREAD) {
        lv_obj_t *item = ui_home_net_item(&ui_icon_thread, ui_skin->link_thread);
        ui_label_text(item, &ui_style_bold, "Thread");
    }
}

// ---- buttons ----

// The button follows its subject, the symbol is lit when the device is on
static void ui_home_tile_sync_cb(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *tile = lv_observer_get_target_obj(observer);
    bool on = lv_subject_get_int(subject) != 0;
    if (on) {
        lv_obj_add_state(tile, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(tile, LV_STATE_CHECKED);
    }
    lv_obj_set_style_image_recolor(lv_obj_get_child(tile, 0),
                                   lv_color_hex(on ? ui_skin->accent : ui_skin->muted), 0);
}

static void ui_home_tile_toggled_cb(lv_event_t *event) {
    lv_subject_set_int(lv_event_get_user_data(event),
                       lv_obj_has_state(lv_event_get_target_obj(event), LV_STATE_CHECKED));
}

static lv_obj_t *ui_home_tile_create(lv_obj_t *parent, const lv_image_dsc_t *symbol,
                                     lv_subject_t *subject) {
    lv_obj_t *tile = ui_box(parent);
    lv_obj_set_size(tile, UI_HOME_TILE, UI_HOME_TILE);
    lv_obj_add_style(tile, &ui_style_tile, 0);
    lv_obj_add_style(tile, &ui_style_tile_on, LV_STATE_CHECKED);
    lv_obj_add_style(tile, &ui_style_tile_pressed, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *image = lv_image_create(tile);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);

    lv_subject_add_observer_obj(subject, ui_home_tile_sync_cb, tile, NULL);
    return tile;
}

// A lamp switches on a click
static void ui_home_tile_switch_create(lv_obj_t *parent, const lv_image_dsc_t *symbol,
                                       lv_subject_t *subject) {
    lv_obj_t *tile = ui_home_tile_create(parent, symbol, subject);
    lv_obj_set_checkable(tile, true);
    lv_obj_add_event_cb(tile, ui_home_tile_toggled_cb, LV_EVENT_VALUE_CHANGED, subject);
}

// ---- the screen ----

void ui_home_create(void) {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_add_style(screen, &ui_style_screen, 0);
    lv_obj_set_scrollable(screen, false);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(screen, UI_PAD, 0);
    lv_obj_set_style_pad_row(screen, UI_GAP, 0);

    // The clock and the date on the left, the city and the networks on the right
    lv_obj_t *bar = ui_box(screen);
    lv_obj_set_size(bar, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *when = ui_flex(bar, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    lv_obj_t *clock = ui_label(when, &ui_style_clock);
    lv_subject_add_observer_obj(ui_subjects.hour, ui_home_clock_update_cb, clock, NULL);
    lv_subject_add_observer_obj(ui_subjects.minute, ui_home_clock_update_cb, clock, NULL);
    lv_obj_t *date = ui_label(when, &ui_style_muted);
    lv_subject_add_observer_obj(ui_subjects.weekday, ui_home_date_update_cb, date, NULL);
    lv_subject_add_observer_obj(ui_subjects.day, ui_home_date_update_cb, date, NULL);
    lv_subject_add_observer_obj(ui_subjects.month, ui_home_date_update_cb, date, NULL);

    lv_obj_t *status =
        ui_flex(bar, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 28);
    lv_label_bind_text(ui_label(status, &ui_style_muted), ui_subjects.city, "%s");
    ui_home_net_box =
        ui_flex(status, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 28);
    lv_subject_add_observer_obj(ui_subjects.net, ui_home_net_update_cb, ui_home_net_box, NULL);
    lv_subject_add_observer_obj(ui_subjects.wifi_ssid, ui_home_net_update_cb, ui_home_net_box,
                                NULL);
    lv_subject_add_observer_obj(ui_subjects.wifi_rssi, ui_home_net_update_cb, ui_home_net_box,
                                NULL);

    // The weather takes what the buttons leave
    lv_obj_t *weather = ui_box(screen);
    lv_obj_set_size(weather, lv_pct(100), 0);
    lv_obj_set_flex_grow(weather, 1);
    lv_obj_set_flex_flow(weather, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(weather, UI_GAP, 0);
    ui_weather_create(weather);

    // Two lamps and the LED strip, which opens its sheet
    lv_obj_t *tiles = ui_box(screen);
    lv_obj_set_size(tiles, lv_pct(100), UI_HOME_TILE);
    lv_obj_set_flex_flow(tiles, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tiles, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(tiles, UI_PAD, 0);
    ui_home_tile_switch_create(tiles, &ui_icon_lamp, ui_subjects.lamp);
    ui_home_tile_switch_create(tiles, &ui_icon_ceiling, ui_subjects.ceiling);
    lv_obj_t *strip = ui_home_tile_create(tiles, &ui_icon_strip, ui_subjects.strip);
    lv_obj_add_event_cb(strip, ui_strip_open_cb, LV_EVENT_CLICKED, NULL);
}
