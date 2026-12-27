#include <stdbool.h>
#include <stddef.h>

#include "ui_internal.h"

#define UI_HOME_TILE 120

static lv_obj_t *ui_page_home_net_box;

// ---- the clock ----

static void ui_page_home_clock_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    if (lv_subject_get_int(ui_subjects.hour) < 0) {
        lv_label_set_text(lv_observer_get_target_obj(observer), "");
        return;
    }
    lv_label_set_text_fmt(lv_observer_get_target_obj(observer), "%02d:%02d",
                          (int)lv_subject_get_int(ui_subjects.hour),
                          (int)lv_subject_get_int(ui_subjects.minute));
}

static void ui_page_home_date_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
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

// The icon of a link in its color
static lv_obj_t *ui_page_home_net_item(const lv_image_dsc_t *symbol, uint32_t color) {
    lv_obj_t *image = lv_image_create(ui_page_home_net_box);
    lv_image_set_src(image, symbol);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    return image;
}

// The crossed out icon of the uplink while it is down, dimmed
static void ui_page_home_net_off(const lv_image_dsc_t *symbol) {
    lv_obj_set_style_image_opa(ui_page_home_net_item(symbol, ui_skin->muted), 115, 0);
}

// The whole icon dark, the arcs the signal reaches lit over it
static void ui_page_home_net_wifi(int level) {
    static const lv_image_dsc_t *const levels[] = {&ui_icon_wifi_1, &ui_icon_wifi_2,
                                                   &ui_icon_wifi_3, &ui_icon_wifi_4};
    lv_obj_t *icon = ui_box(ui_page_home_net_box);
    lv_obj_set_size(icon, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    for (int lit = 0; lit < 2; lit++) {
        lv_obj_t *image = lv_image_create(icon);
        lv_image_set_src(image, lit ? levels[level - 1] : &ui_icon_wifi_4);
        lv_obj_set_style_image_recolor(image,
                                       lv_color_hex(lit ? ui_skin->link_wifi : ui_skin->track), 0);
        lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
        lv_obj_align(image, LV_ALIGN_CENTER, 0, 0);
    }
}

static void ui_page_home_net_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    // The signal moves by a dB or two all the time, the bar is drawn again only for a new level
    static int32_t shown_net = -1;
    static int32_t shown_uplink = -1;
    static int shown_level = -1;
    int32_t net = lv_subject_get_int(ui_subjects.net);
    int32_t uplink = lv_subject_get_int(ui_subjects.uplink);
    int32_t rssi = lv_subject_get_int(ui_subjects.wifi_rssi);
    int level = ui_wifi_level(rssi);
    if (net == shown_net && uplink == shown_uplink &&
        (!(net & UI_NET_WIFI) || level == shown_level)) {
        return;
    }
    shown_net = net;
    shown_uplink = uplink;
    shown_level = level;

    // The uplink stays while it is down, crossed out, so the Thread network of a border router
    // is not taken for it
    int32_t down = uplink & ~net;
    lv_obj_clean(ui_page_home_net_box);
    if (net == 0 && down == 0) {
        ui_label_text(ui_page_home_net_box, &ui_style_muted, "Brak sieci");
    }
    if (net & UI_NET_WIFI) {
        ui_page_home_net_wifi(level);
    } else if (down & UI_NET_WIFI) {
        ui_page_home_net_off(&ui_icon_wifi_off);
    }
    if (net & UI_NET_ETHERNET) {
        ui_page_home_net_item(&ui_icon_ethernet, ui_skin->link_ethernet);
    } else if (down & UI_NET_ETHERNET) {
        ui_page_home_net_off(&ui_icon_ethernet_off);
    }
    if (net & UI_NET_THREAD) {
        ui_page_home_net_item(&ui_icon_thread, ui_skin->link_thread);
    } else if (down & UI_NET_THREAD) {
        ui_page_home_net_off(&ui_icon_thread_off);
    }
}

// ---- buttons ----

// The button follows its subject, its pastel symbol is dimmed while the device is off
static void ui_page_home_tile_sync_cb(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *tile = lv_observer_get_target_obj(observer);
    bool on = lv_subject_get_int(subject) != 0;
    if (on) {
        lv_obj_add_state(tile, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(tile, LV_STATE_CHECKED);
    }
    lv_obj_set_style_image_opa(lv_obj_get_child(tile, 0), on ? LV_OPA_COVER : LV_OPA_80, 0);
}

static void ui_page_home_tile_toggled_cb(lv_event_t *event) {
    lv_subject_set_int(lv_event_get_user_data(event),
                       lv_obj_has_state(lv_event_get_target_obj(event), LV_STATE_CHECKED));
}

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

    lv_subject_add_observer_obj(subject, ui_page_home_tile_sync_cb, tile, NULL);
    return tile;
}

// A lamp switches on a click
static void ui_page_home_tile_switch_create(lv_obj_t *parent, const lv_image_dsc_t *symbol,
                                            lv_subject_t *subject, uint32_t pastel) {
    lv_obj_t *tile = ui_page_home_tile_create(parent, symbol, subject, pastel);
    lv_obj_set_checkable(tile, true);
    lv_obj_add_event_cb(tile, ui_page_home_tile_toggled_cb, LV_EVENT_VALUE_CHANGED, subject);
}

// ---- the screen ----

void ui_page_home_create(lv_obj_t *page) {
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
    lv_obj_t *clock = ui_label(when, &ui_style_clock);
    lv_subject_add_observer_obj(ui_subjects.hour, ui_page_home_clock_update_cb, clock, NULL);
    lv_subject_add_observer_obj(ui_subjects.minute, ui_page_home_clock_update_cb, clock, NULL);
    lv_obj_t *date = ui_label(when, &ui_style_muted);
    lv_subject_add_observer_obj(ui_subjects.weekday, ui_page_home_date_update_cb, date, NULL);
    lv_subject_add_observer_obj(ui_subjects.day, ui_page_home_date_update_cb, date, NULL);
    lv_subject_add_observer_obj(ui_subjects.month, ui_page_home_date_update_cb, date, NULL);

    ui_page_home_net_box =
        ui_flex(bar, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 28);
    lv_subject_add_observer_obj(ui_subjects.net, ui_page_home_net_update_cb, ui_page_home_net_box,
                                NULL);
    lv_subject_add_observer_obj(ui_subjects.uplink, ui_page_home_net_update_cb,
                                ui_page_home_net_box, NULL);
    lv_subject_add_observer_obj(ui_subjects.wifi_rssi, ui_page_home_net_update_cb,
                                ui_page_home_net_box, NULL);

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
