#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "sdkconfig.h"

#include "ui_internal.h"

static const ui_skin_t ui_skin_dark = {
    .background = 0x0F131B,
    .card = 0x1C2331,
    .card_on = 0x262B33,
    .text = 0xFFFFFF,
    .muted = 0xA3A9C4,
    .accent = 0xFFB547,
    .track = 0x394554,
    .bad = 0xCC6B70,
    .tile_edge = 0x1C2331,
    .lamp = 0xFFB38A,
    .ceiling = 0x8EDB8E,
    .strip = 0xB59BFF,
    .day_max = 0xFFBE96,
    .day_min = 0x8FC1F0,
    .link_wifi = 0x5F9EA8,
    .link_ethernet = 0x6FAE84,
    .link_thread = 0xA98AD0,
    .link_internet = 0x8FC1F0,
    .sun = 0xFFB547,
    .cloud = 0xE3E9F0,
    .rain = 0x6BAEE8,
    .snow = 0xBFE0FF,
    .wind = 0x8AA4BE,
    .humidity = 0x6E9ED6,
    .pressure = 0x9D8BCF,
    .precipitation = 0x4FA8A3,
    .daylight = 0xD9A55A,
    .air = {0x9AA5B1, 0x6BB88A, 0xA3BF6A, 0xD9B45A, 0xD98E5F, 0xCC6B70},
};

const ui_skin_t *ui_skin = &ui_skin_dark;

ui_subjects_t ui_subjects;

lv_style_t ui_style_screen, ui_style_card, ui_style_tile, ui_style_tile_on, ui_style_tile_pressed,
    ui_style_forecast, ui_style_text, ui_style_bold, ui_style_clock, ui_style_temp, ui_style_muted,
    ui_style_track, ui_style_accent, ui_style_sheet, ui_style_input, ui_style_caption,
    ui_style_value, ui_style_body_m, ui_style_body_s, ui_style_label_s, ui_style_label_l;
static lv_style_transition_dsc_t ui_tile_transition;

// The pages side by side, the dots under them say which one is shown. The Thread page only where
// Thread runs
#if CONFIG_OPENTHREAD_ENABLED
#define UI_PAGES 3
#else
#define UI_PAGES 2
#endif
static lv_obj_t *ui_pages[UI_PAGES];
static lv_obj_t *ui_page_dots[UI_PAGES];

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

void ui_obj_set_shown(lv_obj_t *obj, bool shown) { lv_obj_set_hidden(obj, !shown); }

int ui_wifi_level(int32_t rssi) {
    return rssi >= -55 ? 4 : (rssi >= -67 ? 3 : (rssi >= -78 ? 2 : 1));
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

    // A button is a card with a border that lights up in its pastel when the device is on
    lv_style_init(&ui_style_tile);
    lv_style_set_bg_color(&ui_style_tile, lv_color_hex(ui_skin->card));
    lv_style_set_bg_opa(&ui_style_tile, LV_OPA_COVER);
    lv_style_set_radius(&ui_style_tile, 22);
    lv_style_set_border_width(&ui_style_tile, 2);
    lv_style_set_border_color(&ui_style_tile, lv_color_hex(ui_skin->tile_edge));
    lv_style_set_transform_pivot_x(&ui_style_tile, lv_pct(50));
    lv_style_set_transform_pivot_y(&ui_style_tile, lv_pct(50));
    lv_style_set_transition(&ui_style_tile, &ui_tile_transition);

    lv_style_init(&ui_style_tile_on);
    lv_style_set_bg_color(&ui_style_tile_on, lv_color_hex(ui_skin->card_on));

    lv_style_init(&ui_style_tile_pressed);
    lv_style_set_transform_scale(&ui_style_tile_pressed, 236);

    // No background, the tiles melt into the card
    lv_style_init(&ui_style_forecast);
    lv_style_set_pad_ver(&ui_style_forecast, 6);
    lv_style_set_pad_hor(&ui_style_forecast, 4);

    lv_style_init(&ui_style_text);
    lv_style_set_text_color(&ui_style_text, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_text, UI_FONT_BODY_L);

    lv_style_init(&ui_style_bold);
    lv_style_set_text_color(&ui_style_bold, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_bold, UI_FONT_TITLE);

    lv_style_init(&ui_style_clock);
    lv_style_set_text_color(&ui_style_clock, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_clock, UI_FONT_DISPLAY_M);

    lv_style_init(&ui_style_temp);
    lv_style_set_text_color(&ui_style_temp, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_temp, UI_FONT_DISPLAY_L);

    lv_style_init(&ui_style_muted);
    lv_style_set_text_color(&ui_style_muted, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_muted, UI_FONT_BODY_L);

    // Small capitals spaced apart, over a value
    lv_style_init(&ui_style_caption);
    lv_style_set_text_color(&ui_style_caption, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_caption, UI_FONT_LABEL_L);
    lv_style_set_text_letter_space(&ui_style_caption, 2);

    // The display font has no accents and no descenders, so its line is lower than the full font's.
    // The room is put back, the baseline lands where the full font puts it
    lv_style_init(&ui_style_value);
    lv_style_set_text_color(&ui_style_value, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_value, UI_FONT_DISPLAY_S);
    lv_style_set_pad_top(&ui_style_value, 8);
    lv_style_set_pad_bottom(&ui_style_value, 3);

    // The name of a row in a card
    lv_style_init(&ui_style_body_m);
    lv_style_set_text_color(&ui_style_body_m, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_body_m, UI_FONT_BODY_M);

    // A note beside a value
    lv_style_init(&ui_style_body_s);
    lv_style_set_text_color(&ui_style_body_s, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_body_s, UI_FONT_BODY_S);

    // The title of a part of a card, small capitals
    lv_style_init(&ui_style_label_s);
    lv_style_set_text_color(&ui_style_label_s, lv_color_hex(ui_skin->muted));
    lv_style_set_text_font(&ui_style_label_s, UI_FONT_LABEL_S);
    lv_style_set_text_letter_space(&ui_style_label_s, 1);

    // A value beside its key
    lv_style_init(&ui_style_label_l);
    lv_style_set_text_color(&ui_style_label_l, lv_color_hex(ui_skin->text));
    lv_style_set_text_font(&ui_style_label_l, UI_FONT_LABEL_L);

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
    lv_style_set_text_font(&ui_style_input, UI_FONT_BODY_L);
    lv_style_set_radius(&ui_style_input, 14);
    lv_style_set_border_width(&ui_style_input, 0);
    lv_style_set_pad_all(&ui_style_input, 14);
}

// A string subject keeps only a pointer, its text goes to a buffer from LVGL's allocator: PSRAM on
// the device
lv_subject_t *ui_string_subject(size_t size) {
    lv_subject_t *subject = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    char *buf = lv_malloc_zeroed(size);
    LV_ASSERT_MALLOC(buf);
    lv_subject_set_string_buffer_static(subject, buf, NULL, size);
    return subject;
}

void ui_string_subject_set(lv_subject_t *subject, const char *text) {
    if (strcmp(lv_subject_get_string(subject), text) != 0) {
        lv_subject_set_string(subject, text);
    }
}

static void ui_subjects_init(void) {
    ui_subjects.net = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.uplink = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.uplink_up = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.wifi_rssi = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_none = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_wifi = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_wifi_down = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_ethernet = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_ethernet_down = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_thread = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.net_thread_down = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_ready = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_kind = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.night = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.weather_text = ui_string_subject(40);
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
    ui_subjects.device_name = ui_string_subject(32);
    ui_subjects.device_id = ui_string_subject(13);
    ui_subjects.version = ui_string_subject(32);
    ui_subjects.idf_version = ui_string_subject(24);
    ui_subjects.uptime = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.boot_time = ui_string_subject(16);
    ui_subjects.dram_free = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.dram_size = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.dram_min = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.dram_min_at = ui_string_subject(16);
    ui_subjects.dram_block = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.psram_free = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.psram_size = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.fs_used = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.fs_size = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.chip = ui_string_subject(16);
    ui_subjects.chip_rev = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.cores = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.cpu_mhz = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.chip_temp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.radios = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.flash_size = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.ssid = ui_string_subject(33);
    ui_subjects.ip = ui_string_subject(40);
    ui_subjects.restart = lv_subject_create(LV_SUBJECT_TYPE_INT);
#if CONFIG_OPENTHREAD_ENABLED
    ui_subjects.thread_known = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_joined = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_attached = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_leave = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_role = ui_string_subject(12);
    ui_subjects.thread_network = ui_string_subject(17);
    ui_subjects.thread_channel = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_panid = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_xpan = ui_string_subject(17);
    ui_subjects.thread_partition = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_eui64 = ui_string_subject(17);
    ui_subjects.thread_tx_power = ui_string_subject(12);
    ui_subjects.thread_omr = ui_string_subject(45);
    ui_subjects.thread_mac_tx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_retry = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_retry_pct = ui_string_subject(16);
    ui_subjects.thread_mac_no_ack = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_cca = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_cca_pct = ui_string_subject(16);
    ui_subjects.thread_mac_busy = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_busy_pct = ui_string_subject(16);
    ui_subjects.thread_mac_rx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mac_fcs = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ip_tx_ok = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ip_tx_fail = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ip_rx_ok = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ip_rx_fail = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mle_detached = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mle_partitions = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mle_parent_changes = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mle_router = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mle_leader = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_buffers_free = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_buffers_peak = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_buffers_used_pct = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_buffers_peak_pct = lv_subject_create(LV_SUBJECT_TYPE_INT);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    ui_subjects.thread_traffic = ui_string_subject(40);
    ui_subjects.thread_ethernet = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_omr_own = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_routing = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_routing_text = ui_string_subject(12);
    ui_subjects.thread_srp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_srp_text = ui_string_subject(16);
    ui_subjects.thread_in_bytes = ui_string_subject(12);
    ui_subjects.thread_out_bytes = ui_string_subject(12);
    ui_subjects.thread_in_pkts = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_out_pkts = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ra_rx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ra_tx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_ra_fail = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_rs_rx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_rs_tx = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_rs_fail = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_lan_routers = lv_subject_create(LV_SUBJECT_TYPE_INT);
#else
    ui_subjects.thread_radio = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_parent = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_mesh = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_br = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_no_br = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_parent_rssi = ui_string_subject(12);
    ui_subjects.thread_parent_rloc16 = ui_string_subject(16);
    ui_subjects.thread_srp_client = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_srp_client_text = ui_string_subject(16);
    ui_subjects.thread_srp_service = ui_string_subject(32);
    ui_subjects.thread_srp_server = ui_string_subject(48);
    ui_subjects.thread_nat64 = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_subjects.thread_nat64_text = ui_string_subject(12);
    ui_subjects.thread_nat64_prefix = ui_string_subject(48);
#endif
#endif

    // Nothing is known until the adapters feed the screen
    lv_subject_set_int(ui_subjects.net_none, 1);
    for (int i = 0; i < UI_FORECAST_DAYS; i++) {
        lv_subject_set_int(ui_subjects.forecast_kind[i], UI_WEATHER_CLOUDY);
    }
}

// ---- the pages ----

static void ui_page_dots_update_cb(lv_event_t *event) {
    lv_obj_t *active = lv_tileview_get_tile_active(lv_event_get_target_obj(event));
    for (int i = 0; i < UI_PAGES; i++) {
        bool on = ui_pages[i] == active;
        lv_obj_set_width(ui_page_dots[i], on ? 20 : 6);
        lv_obj_set_style_bg_color(ui_page_dots[i],
                                  lv_color_hex(on ? ui_skin->accent : ui_skin->track), 0);
        lv_obj_set_style_bg_opa(ui_page_dots[i], on ? LV_OPA_COVER : LV_OPA_60, 0);
    }
}

// The pages slide under the finger, the dots stay at the bottom
static void ui_pages_create(lv_obj_t *screen) {
    lv_obj_t *tileview = lv_tileview_create(screen);
    lv_obj_set_size(tileview, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(tileview, LV_OPA_TRANSP, 0);
    lv_obj_set_scrollbar_mode(tileview, LV_SCROLLBAR_MODE_OFF);
    for (int i = 0; i < UI_PAGES; i++) {
        lv_dir_t dir = i == 0 ? LV_DIR_RIGHT : (i == UI_PAGES - 1 ? LV_DIR_LEFT : LV_DIR_HOR);
        ui_pages[i] = lv_tileview_add_tile(tileview, i, 0, dir);
        lv_obj_set_scrollable(ui_pages[i], false);
    }
    ui_page_home_create(ui_pages[0]);
    ui_page_device_create(ui_pages[1]);
#if CONFIG_OPENTHREAD_ENABLED
    ui_page_thread_create(ui_pages[2]);
#endif

    lv_obj_t *dots =
        ui_flex(screen, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, 8);
    lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -9);
    for (int i = 0; i < UI_PAGES; i++) {
        ui_page_dots[i] = ui_box(dots);
        lv_obj_set_size(ui_page_dots[i], 6, 6);
        lv_obj_set_style_radius(ui_page_dots[i], 3, 0);
    }
    lv_obj_add_event_cb(tileview, ui_page_dots_update_cb, LV_EVENT_VALUE_CHANGED, NULL);
    // The tileview knows its active page only once one is set
    lv_tileview_set_tile(tileview, ui_pages[0], LV_ANIM_OFF);
    lv_obj_send_event(tileview, LV_EVENT_VALUE_CHANGED, NULL);
}

// ---- the start ----

const ui_subjects_t *ui_create(void) {
    ui_styles_init();
    ui_subjects_init();
    lv_obj_t *screen = lv_screen_active();
    lv_obj_add_style(screen, &ui_style_screen, 0);
    lv_obj_set_scrollable(screen, false);
    ui_pages_create(screen);
    ui_screen_saver_create();
    return &ui_subjects;
}

void ui_time_set(const struct tm *local) {
    ui_page_home_time_set(local);
    ui_card_weather_time_set(local);
    ui_screen_saver_time_set(local);
}
