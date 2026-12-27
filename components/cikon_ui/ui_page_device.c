#include <ctype.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "ui_internal.h"

#define UI_PAGE_DEVICE_SIDE_W 420
#define UI_PAGE_DEVICE_SEGMENTS 31
#define UI_PAGE_DEVICE_SEGMENT_GAP 5
// Longer addresses get the shorter key, so the longest IPv6 still fits the line
#define UI_PAGE_DEVICE_IP_LONG 36

// A bar of small segments: what is used, what was used at the worst moment, the rest is free
typedef struct {
    lv_obj_t *block;
    lv_obj_t *text;
    lv_obj_t *segments;
    uint32_t color;
    int32_t segment_w; // 0 fills the width with the segments
    int lit;
    int peak;
} ui_page_device_bar_t;

static lv_style_t ui_page_device_style_card;

static lv_obj_t *ui_page_device_dram, *ui_page_device_dram_value, *ui_page_device_dram_size,
    *ui_page_device_dram_used, *ui_page_device_dram_peak, *ui_page_device_dram_free,
    *ui_page_device_low_row, *ui_page_device_low, *ui_page_device_low_at, *ui_page_device_block_row,
    *ui_page_device_block;
static ui_page_device_bar_t ui_page_device_dram_bar;

static lv_obj_t *ui_page_device_radio_row, *ui_page_device_radios, *ui_page_device_flash_row,
    *ui_page_device_flash;

static ui_page_device_bar_t ui_page_device_psram, ui_page_device_fs;
static lv_obj_t *ui_page_device_storage;

static lv_obj_t *ui_page_device_link_icon, *ui_page_device_link_name, *ui_page_device_link_detail,
    *ui_page_device_ip_row, *ui_page_device_ip_key, *ui_page_device_ip;

// ---- building blocks ----

static lv_obj_t *ui_page_device_card(lv_obj_t *parent) {
    lv_obj_t *card = ui_box(parent);
    lv_obj_add_style(card, &ui_page_device_style_card, 0);
    return card;
}

static lv_obj_t *ui_page_device_caption(lv_obj_t *parent, const char *text) {
    return ui_label_text(parent, &ui_style_caption, text);
}

// A caption without the wide spacing, for numbers and lower case
static lv_obj_t *ui_page_device_note(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = ui_page_device_caption(parent, text);
    lv_obj_set_style_text_letter_space(label, 0, 0);
    return label;
}

// The number of a size into buf, returns its unit: KB below a megabyte, else MB with three digits
// at most, a decimal comma and no trailing zero, e.g. "12,4", "1,38", "16"
static const char *ui_page_device_size_text(char *buf, size_t len, int32_t bytes) {
    const int32_t mb = 1024 * 1024;
    if (bytes < mb) {
        snprintf(buf, len, "%d", (int)(bytes / 1024));
        return "KB";
    }
    int32_t scale = bytes < 10 * mb ? 100 : 10;
    int32_t value = (int32_t)(((int64_t)bytes * scale + mb / 2) / mb);
    int32_t whole = value / scale;
    int32_t part = value % scale;
    if (scale == 100 && part % 10 == 0) {
        part /= 10;
        scale = 10;
    }
    if (part == 0) {
        snprintf(buf, len, "%d", (int)whole);
    } else {
        snprintf(buf, len, scale == 100 ? "%d,%02d" : "%d,%d", (int)whole, (int)part);
    }
    return "MB";
}

// "wolne 12,4 z 16 MB", the unit twice only when the two differ
static void ui_page_device_free_text(char *buf, size_t len, int32_t free, int32_t size) {
    char free_num[12];
    char size_num[12];
    const char *free_unit = ui_page_device_size_text(free_num, sizeof(free_num), free);
    const char *size_unit = ui_page_device_size_text(size_num, sizeof(size_num), size);
    if (strcmp(free_unit, size_unit) == 0) {
        snprintf(buf, len, "wolne %s z %s %s", free_num, size_num, size_unit);
    } else {
        snprintf(buf, len, "wolne %s %s z %s %s", free_num, free_unit, size_num, size_unit);
    }
}

// ---- the header: the name and the version, how long it runs ----

static void ui_page_device_version_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    const char *version = lv_subject_get_string(ui_subjects.version);
    const char *idf = lv_subject_get_string(ui_subjects.idf_version);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    if (idf[0] == '\0') {
        lv_label_set_text(label, version);
    } else if (version[0] == '\0') {
        lv_label_set_text_fmt(label, "IDF %s", idf);
    } else {
        lv_label_set_text_fmt(label, "%s, IDF %s", version, idf);
    }
}

static void ui_page_device_boot_time_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    const char *since = lv_subject_get_string(subject);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    if (since[0] == '\0') {
        lv_label_set_text(label, "CZAS PRACY");
    } else {
        lv_label_set_text_fmt(label, "DZIAŁA OD %s", since);
    }
}

static void ui_page_device_uptime_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t minutes = lv_subject_get_int(subject) / 60;
    int32_t hours = minutes / 60;
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    if (lv_subject_get_int(subject) <= 0) {
        lv_label_set_text(label, "");
    } else if (hours >= 24) {
        lv_label_set_text_fmt(label, "%d d %d h", (int)(hours / 24), (int)(hours % 24));
    } else if (hours > 0) {
        lv_label_set_text_fmt(label, "%d h %d min", (int)hours, (int)(minutes % 60));
    } else {
        lv_label_set_text_fmt(label, "%d min", (int)minutes);
    }
}

static void ui_page_device_header_create(lv_obj_t *page) {
    lv_obj_t *bar = ui_box(page);
    lv_obj_set_size(bar, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(bar, 6, 0);

    // The name and the version, the id under them
    lv_obj_t *who = ui_flex(bar, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 2);
    lv_obj_t *title = ui_flex(who, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 10);
    lv_obj_t *name = ui_label(title, &ui_style_bold);
    lv_label_bind_text(name, ui_subjects.device_name, NULL);
    lv_obj_t *version = ui_page_device_note(title, "");
    lv_obj_set_style_pad_bottom(version, 3, 0);
    lv_subject_add_observer_obj(ui_subjects.version, ui_page_device_version_update_cb, version,
                                NULL);
    lv_subject_add_observer_obj(ui_subjects.idf_version, ui_page_device_version_update_cb, version,
                                NULL);
    lv_obj_t *id = ui_page_device_note(who, "");
    lv_label_bind_text(id, ui_subjects.device_id, NULL);

    lv_obj_t *since = ui_flex(bar, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 2);
    lv_obj_align(since, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *boot = ui_label(since, &ui_style_caption);
    lv_subject_add_observer_obj(ui_subjects.boot_time, ui_page_device_boot_time_update_cb, boot,
                                NULL);
    lv_obj_t *uptime = ui_label(since, &ui_style_bold);
    lv_subject_add_observer_obj(ui_subjects.uptime, ui_page_device_uptime_update_cb, uptime, NULL);
}

// ---- the processor: the name large, its numbers as tinted pills, then quiet lines ----

// The value font has only capitals
static void ui_page_device_chip_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    const char *chip = lv_subject_get_string(subject);
    char name[16];
    size_t i = 0;
    for (; chip[i] != '\0' && i < sizeof(name) - 1; i++) {
        name[i] = (char)toupper((unsigned char)chip[i]);
    }
    name[i] = '\0';
    lv_label_set_text(lv_observer_get_target_obj(observer), name);
}

static void ui_page_device_chip_rev_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    int32_t rev = lv_subject_get_int(ui_subjects.chip_rev);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    lv_obj_set_hidden(label, lv_subject_get_string(ui_subjects.chip)[0] == '\0');
    lv_label_set_text_fmt(label, "rev %d.%d", (int)(rev / 100), (int)(rev % 100));
}

// A pill tinted with its pastel, the text in the pastel itself; returns the text
static lv_obj_t *ui_page_device_pill_create(lv_obj_t *parent, uint32_t color) {
    lv_obj_t *pill =
        ui_flex(parent, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(pill, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_20, 0);
    lv_obj_set_style_radius(pill, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(pill, 14, 0);
    lv_obj_set_style_pad_ver(pill, 7, 0);
    lv_obj_t *label = ui_page_device_note(pill, "");
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_letter_space(label, 1, 0);
    return label;
}

static void ui_page_device_cores_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t cores = lv_subject_get_int(subject);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    lv_obj_set_hidden(lv_obj_get_parent(label), cores <= 0);
    int32_t last = cores % 10;
    int32_t teen = cores % 100;
    const char *word = cores == 1                                             ? "rdzeń"
                       : (last >= 2 && last <= 4 && (teen < 12 || teen > 14)) ? "rdzenie"
                                                                              : "rdzeni";
    lv_label_set_text_fmt(label, "%d %s", (int)cores, word);
}

static void ui_page_device_mhz_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t mhz = lv_subject_get_int(subject);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    lv_obj_set_hidden(lv_obj_get_parent(label), mhz <= 0);
    lv_label_set_text_fmt(label, "%d MHz", (int)mhz);
}

static void ui_page_device_temp_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    int32_t temp = lv_subject_get_int(subject);
    lv_obj_t *label = lv_observer_get_target_obj(observer);
    lv_obj_set_hidden(lv_obj_get_parent(label), temp == 0);
    lv_label_set_text_fmt(label, "%d °C", (int)temp);
}

// A thin line with the key on the left; *right gets the side to fill
static lv_obj_t *ui_page_device_spec_row_create(lv_obj_t *parent, const char *key,
                                                lv_obj_t **right) {
    lv_obj_t *row = ui_box(parent);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(row, 12, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(row, 1, 0);
    lv_obj_set_style_border_color(row, lv_color_hex(ui_skin->track), 0);
    lv_obj_set_style_border_opa(row, LV_OPA_60, 0);
    lv_obj_t *name = ui_page_device_caption(row, key);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
    *right = ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, 5);
    lv_obj_align(*right, LV_ALIGN_RIGHT_MID, 0, 0);
    return row;
}

static void ui_page_device_radio_add(const lv_image_dsc_t *icon, uint32_t color, const char *name) {
    lv_obj_t *image = lv_image_create(ui_page_device_radios);
    lv_image_set_src(image, icon);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_t *label = ui_page_device_note(ui_page_device_radios, name);
    lv_obj_set_style_text_color(label, lv_color_hex(ui_skin->text), 0);
    lv_obj_set_style_margin_right(label, 8, 0);
}

static void ui_page_device_radios_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    int32_t radios = lv_subject_get_int(subject);
    lv_obj_set_hidden(ui_page_device_radio_row, radios == 0);
    lv_obj_clean(ui_page_device_radios);
    if (radios & UI_RADIO_WIFI) {
        ui_page_device_radio_add(&ui_icon_radio_wifi, ui_skin->link_wifi,
                                 (radios & UI_RADIO_WIFI_6) ? "Wi-Fi 6" : "Wi-Fi");
    }
    bool classic = radios & UI_RADIO_BT_CLASSIC;
    bool ble = radios & UI_RADIO_BLE;
    bool ble_5 = radios & UI_RADIO_BLE_5;
    if (classic || ble) {
        const char *name = !ble      ? "BT"
                           : classic ? (ble_5 ? "BT + BLE 5" : "BT + BLE")
                           : ble_5   ? "BLE 5"
                                     : "BLE";
        ui_page_device_radio_add(&ui_icon_radio_bluetooth, ui_skin->humidity, name);
    }
    if (radios & UI_RADIO_IEEE802154) {
        ui_page_device_radio_add(&ui_icon_radio_mesh, ui_skin->link_thread, "802.15.4");
    }
    lv_obj_t *last = lv_obj_get_child(ui_page_device_radios, -1);
    if (last != NULL) {
        lv_obj_set_style_margin_right(last, 0, 0);
    }
}

static void ui_page_device_flash_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    int32_t size = lv_subject_get_int(subject);
    lv_obj_set_hidden(ui_page_device_flash_row, size <= 0);
    char text[12];
    const char *unit = ui_page_device_size_text(text, sizeof(text), size);
    lv_label_set_text_fmt(ui_page_device_flash, "%s %s", text, unit);
}

static void ui_page_device_cpu_card_create(lv_obj_t *parent) {
    lv_obj_t *card = ui_page_device_card(parent);
    lv_obj_set_size(card, lv_pct(100), 0);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_bottom(card, 10, 0);

    ui_page_device_caption(card, "PROCESOR");
    lv_obj_t *title = ui_flex(card, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 10);
    lv_obj_t *chip = ui_label(title, &ui_style_value);
    lv_subject_add_observer_obj(ui_subjects.chip, ui_page_device_chip_update_cb, chip, NULL);
    lv_obj_t *rev = ui_page_device_note(title, "");
    lv_obj_set_style_pad_bottom(rev, 8, 0);
    lv_subject_add_observer_obj(ui_subjects.chip, ui_page_device_chip_rev_update_cb, rev, NULL);
    lv_subject_add_observer_obj(ui_subjects.chip_rev, ui_page_device_chip_rev_update_cb, rev, NULL);

    lv_obj_t *pills = ui_flex(card, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
    lv_obj_set_style_margin_ver(pills, 12, 0);
    lv_subject_add_observer_obj(ui_subjects.cores, ui_page_device_cores_update_cb,
                                ui_page_device_pill_create(pills, ui_skin->strip), NULL);
    lv_subject_add_observer_obj(ui_subjects.cpu_mhz, ui_page_device_mhz_update_cb,
                                ui_page_device_pill_create(pills, ui_skin->link_wifi), NULL);
    lv_subject_add_observer_obj(ui_subjects.chip_temp, ui_page_device_temp_update_cb,
                                ui_page_device_pill_create(pills, ui_skin->lamp), NULL);

    ui_page_device_radio_row =
        ui_page_device_spec_row_create(card, "RADIO", &ui_page_device_radios);
    lv_subject_add_observer_obj(ui_subjects.radios, ui_page_device_radios_update_cb,
                                ui_page_device_radio_row, NULL);
    lv_obj_t *flash_right;
    ui_page_device_flash_row = ui_page_device_spec_row_create(card, "FLASH", &flash_right);
    ui_page_device_flash = ui_page_device_note(flash_right, "");
    lv_obj_set_style_text_color(ui_page_device_flash, lv_color_hex(ui_skin->text), 0);
    lv_subject_add_observer_obj(ui_subjects.flash_size, ui_page_device_flash_update_cb,
                                ui_page_device_flash_row, NULL);
}

// ---- the bars of small segments ----

static void ui_page_device_segments_draw_cb(lv_event_t *event) {
    const ui_page_device_bar_t *bar = lv_event_get_user_data(event);
    lv_area_t area;
    lv_obj_get_coords(bar->segments, &area);
    int32_t width = lv_area_get_width(&area);
    int32_t segment_w = bar->segment_w;
    if (segment_w == 0) {
        segment_w = (width - (UI_PAGE_DEVICE_SEGMENTS - 1) * UI_PAGE_DEVICE_SEGMENT_GAP) /
                    UI_PAGE_DEVICE_SEGMENTS;
    }
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = segment_w > 8 ? 3 : 2;
    for (int i = 0; i < UI_PAGE_DEVICE_SEGMENTS; i++) {
        lv_area_t segment = area;
        segment.x1 = area.x1 + i * (width - segment_w) / (UI_PAGE_DEVICE_SEGMENTS - 1);
        segment.x2 = segment.x1 + segment_w - 1;
        if (i < bar->lit) {
            dsc.bg_color = lv_color_hex(bar->color);
            dsc.bg_opa = LV_OPA_COVER;
        } else if (i < bar->peak) {
            dsc.bg_color = lv_color_hex(bar->color);
            dsc.bg_opa = LV_OPA_30;
        } else {
            dsc.bg_color = lv_color_hex(ui_skin->track);
            dsc.bg_opa = LV_OPA_60;
        }
        lv_draw_rect(lv_event_get_layer(event), &dsc, &segment);
    }
}

static void ui_page_device_segments_create(lv_obj_t *parent, ui_page_device_bar_t *bar,
                                           int32_t height) {
    bar->segments = ui_box(parent);
    lv_obj_set_size(bar->segments, lv_pct(100), height);
    lv_obj_add_event_cb(bar->segments, ui_page_device_segments_draw_cb, LV_EVENT_DRAW_MAIN, bar);
}

// How many segments stand for the used part, at least one while anything is used
static int ui_page_device_segments_lit(int32_t free, int32_t size) {
    int lit = (int)(((int64_t)(size - free) * UI_PAGE_DEVICE_SEGMENTS + size / 2) / size);
    return lit == 0 && free < size ? 1 : lit;
}

static void ui_page_device_segments_set(ui_page_device_bar_t *bar, int lit, int peak) {
    if (lit != bar->lit || peak != bar->peak) {
        bar->lit = lit;
        bar->peak = peak;
        lv_obj_invalidate(bar->segments);
    }
}

// ---- PSRAM and LittleFS: the name and what is free over a thin bar ----

static void ui_page_device_bar_create(lv_obj_t *parent, ui_page_device_bar_t *bar, const char *name,
                                      uint32_t color) {
    bar->color = color;
    bar->segment_w = 8;
    bar->block = ui_flex(parent, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 8);
    lv_obj_set_width(bar->block, lv_pct(100));
    lv_obj_t *head = ui_box(bar->block);
    lv_obj_set_size(head, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_t *title = ui_page_device_caption(head, name);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, 0);
    bar->text = ui_page_device_note(head, "");
    lv_obj_align(bar->text, LV_ALIGN_RIGHT_MID, 0, 0);
    ui_page_device_segments_create(bar->block, bar, 10);
}

static void ui_page_device_bar_set(ui_page_device_bar_t *bar, int32_t free, int32_t size) {
    lv_obj_set_hidden(bar->block, size <= 0);
    lv_obj_set_hidden(ui_page_device_storage, lv_subject_get_int(ui_subjects.psram_size) <= 0 &&
                                                  lv_subject_get_int(ui_subjects.fs_size) <= 0);
    if (size <= 0) {
        return;
    }
    char text[40];
    ui_page_device_free_text(text, sizeof(text), free, size);
    lv_label_set_text(bar->text, text);
    ui_page_device_segments_set(bar, ui_page_device_segments_lit(free, size), 0);
}

static void ui_page_device_psram_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    ui_page_device_bar_set(&ui_page_device_psram, lv_subject_get_int(ui_subjects.psram_free),
                           lv_subject_get_int(ui_subjects.psram_size));
}

static void ui_page_device_fs_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    int32_t size = lv_subject_get_int(ui_subjects.fs_size);
    ui_page_device_bar_set(&ui_page_device_fs, size - lv_subject_get_int(ui_subjects.fs_used),
                           size);
}

// ---- memory: DRAM now and at its worst moment since boot, PSRAM and LittleFS under it ----

// A small square in the colour of a part of the bar, then what that part is; returns the text
static lv_obj_t *ui_page_device_key_create(lv_obj_t *parent, uint32_t color, lv_opa_t opa) {
    lv_obj_t *key = ui_flex(parent, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
    lv_obj_t *square = ui_box(key);
    lv_obj_set_size(square, 12, 12);
    lv_obj_set_style_radius(square, 3, 0);
    lv_obj_set_style_bg_color(square, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(square, opa, 0);
    return ui_page_device_note(key, "");
}

static void ui_page_device_dram_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    int32_t free = lv_subject_get_int(ui_subjects.dram_free);
    int32_t size = lv_subject_get_int(ui_subjects.dram_size);
    int32_t least = lv_subject_get_int(ui_subjects.dram_min);
    int32_t block = lv_subject_get_int(ui_subjects.dram_block);
    const char *at = lv_subject_get_string(ui_subjects.dram_min_at);
    bool known = size > 0 && free > 0;
    lv_obj_set_hidden(ui_page_device_dram, !known);
    if (!known) {
        return;
    }
    char text[12];
    const char *unit = ui_page_device_size_text(text, sizeof(text), size);
    lv_label_set_text_fmt(ui_page_device_dram_value, "%d", (int)(free / 1024));
    lv_label_set_text_fmt(ui_page_device_dram_size, "z %s %s", text, unit);
    lv_label_set_text_fmt(ui_page_device_dram_used, "zajęte %d KB", (int)((size - free) / 1024));
    lv_label_set_text_fmt(ui_page_device_dram_free, "wolne %d KB", (int)(free / 1024));

    bool least_known = least > 0 && least <= size;
    lv_obj_set_hidden(lv_obj_get_parent(ui_page_device_dram_peak), !least_known);
    lv_obj_set_hidden(ui_page_device_low_row, !least_known);
    int peak = 0;
    if (least_known) {
        lv_label_set_text_fmt(ui_page_device_dram_peak, "szczyt %d KB",
                              (int)((size - least) / 1024));
        lv_label_set_text_fmt(ui_page_device_low, "%d KB", (int)(least / 1024));
        lv_label_set_text(ui_page_device_low_at, at);
        lv_obj_set_hidden(ui_page_device_low_at, at[0] == '\0');
        peak = ui_page_device_segments_lit(least, size);
    }
    lv_obj_set_hidden(ui_page_device_block_row, block <= 0);
    lv_label_set_text_fmt(ui_page_device_block, "%d KB", (int)(block / 1024));
    ui_page_device_segments_set(&ui_page_device_dram_bar, ui_page_device_segments_lit(free, size),
                                peak);
}

// A line of the key and its value on the right, a little lower than the processor's lines
static lv_obj_t *ui_page_device_memory_row_create(lv_obj_t *parent, const char *key,
                                                  lv_obj_t **right) {
    lv_obj_t *row = ui_page_device_spec_row_create(parent, key, right);
    lv_obj_set_style_pad_ver(row, 9, 0);
    lv_obj_set_flex_align(*right, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    return row;
}

static void ui_page_device_dram_create(lv_obj_t *card) {
    ui_page_device_dram =
        ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 2);
    lv_obj_set_width(ui_page_device_dram, lv_pct(100));
    lv_obj_t *line =
        ui_flex(ui_page_device_dram, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 8);
    ui_page_device_dram_value = ui_label(line, &ui_style_value);
    lv_obj_t *unit = ui_label_text(line, &ui_style_muted, "KB wolne");
    lv_obj_set_style_pad_bottom(unit, 6, 0);
    ui_page_device_dram_size = ui_page_device_note(ui_page_device_dram, "");

    ui_page_device_dram_bar.color = ui_skin->ceiling;
    ui_page_device_dram_bar.segment_w = 0;
    ui_page_device_segments_create(ui_page_device_dram, &ui_page_device_dram_bar, 22);
    lv_obj_set_style_margin_top(ui_page_device_dram_bar.segments, 12, 0);

    lv_obj_t *legend = ui_flex(ui_page_device_dram, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN,
                               LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_width(legend, lv_pct(100));
    lv_obj_set_style_margin_top(legend, 12, 0);
    lv_obj_set_style_margin_bottom(legend, 6, 0);
    ui_page_device_dram_used = ui_page_device_key_create(legend, ui_skin->ceiling, LV_OPA_COVER);
    ui_page_device_dram_peak = ui_page_device_key_create(legend, ui_skin->ceiling, LV_OPA_30);
    ui_page_device_dram_free = ui_page_device_key_create(legend, ui_skin->track, LV_OPA_60);

    lv_obj_t *right;
    ui_page_device_low_row =
        ui_page_device_memory_row_create(ui_page_device_dram, "NAJMNIEJ WOLNE", &right);
    ui_page_device_low = ui_label(right, &ui_style_text);
    ui_page_device_low_at = ui_page_device_note(right, "");
    lv_obj_set_style_margin_left(ui_page_device_low_at, 6, 0);
    lv_obj_set_style_pad_bottom(ui_page_device_low_at, 2, 0);
    ui_page_device_block_row =
        ui_page_device_memory_row_create(ui_page_device_dram, "NAJWIĘKSZY BLOK", &right);
    ui_page_device_block = ui_label(right, &ui_style_text);

    lv_subject_t *const subjects[] = {ui_subjects.dram_free, ui_subjects.dram_size,
                                      ui_subjects.dram_min, ui_subjects.dram_min_at,
                                      ui_subjects.dram_block};
    for (size_t i = 0; i < sizeof(subjects) / sizeof(subjects[0]); i++) {
        lv_subject_add_observer_obj(subjects[i], ui_page_device_dram_update_cb, card, NULL);
    }
}

static void ui_page_device_storage_create(lv_obj_t *card) {
    ui_page_device_storage =
        ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
    lv_obj_set_width(ui_page_device_storage, lv_pct(100));
    lv_obj_set_style_margin_top(ui_page_device_storage, 12, 0);
    ui_page_device_bar_create(ui_page_device_storage, &ui_page_device_psram, "PSRAM",
                              ui_skin->strip);
    ui_page_device_bar_create(ui_page_device_storage, &ui_page_device_fs, "LITTLEFS",
                              ui_skin->lamp);
    lv_subject_add_observer_obj(ui_subjects.psram_free, ui_page_device_psram_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.psram_size, ui_page_device_psram_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.fs_used, ui_page_device_fs_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.fs_size, ui_page_device_fs_update_cb, card, NULL);
}

static void ui_page_device_memory_card_create(lv_obj_t *parent) {
    lv_obj_t *card = ui_page_device_card(parent);
    lv_obj_set_size(card, 0, lv_pct(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card, 2, 0);
    ui_page_device_caption(card, "DRAM");
    ui_page_device_dram_create(card);
    // PSRAM and LittleFS at the bottom of the card
    lv_obj_t *gap = ui_box(card);
    lv_obj_set_size(gap, 1, 0);
    lv_obj_set_flex_grow(gap, 1);
    ui_page_device_storage_create(card);
}

// ---- the network: the uplink on one baseline, its icon, name and a detail, the address under it
// ----

// shift and scale put each icon's drawing on the middle of the capitals, as high as they are
static void ui_page_device_link_icon_set(const lv_image_dsc_t *icon, uint32_t color, int32_t shift,
                                         int32_t scale) {
    if (lv_image_get_src(ui_page_device_link_icon) != icon) {
        lv_image_set_src(ui_page_device_link_icon, icon);
    }
    lv_obj_set_style_image_recolor(ui_page_device_link_icon, lv_color_hex(color), 0);
    lv_obj_set_style_image_opa(ui_page_device_link_icon, LV_OPA_COVER, 0);
    lv_obj_set_style_translate_y(ui_page_device_link_icon, shift, 0);
    lv_image_set_scale(ui_page_device_link_icon, scale);
    lv_obj_set_hidden(ui_page_device_link_icon, false);
}

// The uplink the device is set up to use, crossed out and dimmed while it is down
static void ui_page_device_link_down(int32_t uplink) {
    if (uplink == UI_NET_ETHERNET) {
        ui_page_device_link_icon_set(&ui_icon_ethernet_off, ui_skin->muted, 1, LV_SCALE_NONE);
        lv_label_set_text(ui_page_device_link_name, "Ethernet");
    } else if (uplink == UI_NET_WIFI) {
        ui_page_device_link_icon_set(&ui_icon_wifi_off, ui_skin->muted, -1, LV_SCALE_NONE);
        lv_label_set_text(ui_page_device_link_name, "Wi-Fi");
    } else {
        ui_page_device_link_icon_set(&ui_icon_thread_off, ui_skin->muted, 1, 176);
        lv_label_set_text(ui_page_device_link_name, "Thread");
    }
    lv_obj_set_style_image_opa(ui_page_device_link_icon, 115, 0);
    lv_label_set_text(ui_page_device_link_detail, "ROZŁĄCZONY");
    lv_obj_set_hidden(ui_page_device_link_detail, false);
    lv_obj_set_hidden(ui_page_device_ip_row, true);
}

// The uplink first, like the network adapter picks it: Ethernet, Wi-Fi, Thread
static void ui_page_device_link_update_cb(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    static const lv_image_dsc_t *const levels[] = {&ui_icon_wifi_1, &ui_icon_wifi_2,
                                                   &ui_icon_wifi_3, &ui_icon_wifi_4};
    int32_t net = lv_subject_get_int(ui_subjects.net);
    int32_t uplink = lv_subject_get_int(ui_subjects.uplink);
    const char *ip = lv_subject_get_string(ui_subjects.ip);
    bool detail = false;
    if (uplink != 0 && !(net & uplink)) {
        ui_page_device_link_down(uplink);
        return;
    }
    if (net & UI_NET_ETHERNET) {
        ui_page_device_link_icon_set(&ui_icon_ethernet, ui_skin->link_ethernet, 1, LV_SCALE_NONE);
        lv_label_set_text(ui_page_device_link_name, "Ethernet");
    } else if (net & UI_NET_WIFI) {
        int32_t rssi = lv_subject_get_int(ui_subjects.wifi_rssi);
        const char *ssid = lv_subject_get_string(ui_subjects.ssid);
        ui_page_device_link_icon_set(levels[ui_wifi_level(rssi) - 1], ui_skin->link_wifi, -1,
                                     LV_SCALE_NONE);
        lv_label_set_text(ui_page_device_link_name, ssid[0] != '\0' ? ssid : "Wi-Fi");
        lv_label_set_text_fmt(ui_page_device_link_detail, "%d dBm", (int)rssi);
        detail = true;
    } else if (net & UI_NET_THREAD) {
        ui_page_device_link_icon_set(&ui_icon_thread, ui_skin->link_thread, 1, 176);
        lv_label_set_text(ui_page_device_link_name, "Thread");
    } else {
        lv_obj_set_hidden(ui_page_device_link_icon, true);
        lv_label_set_text(ui_page_device_link_name, "Brak sieci");
    }
    lv_obj_set_hidden(ui_page_device_link_detail, !detail);
    lv_obj_set_hidden(ui_page_device_ip_row, net == 0 || ip[0] == '\0');
    lv_label_set_text(ui_page_device_ip_key,
                      strlen(ip) > UI_PAGE_DEVICE_IP_LONG ? "ADRES" : "ADRES IP");
    lv_label_set_text(ui_page_device_ip, ip);
}

static void ui_page_device_network_card_create(lv_obj_t *parent) {
    lv_obj_t *card = ui_page_device_card(parent);
    lv_obj_set_size(card, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_bottom(card, 10, 0);
    ui_page_device_caption(card, "SIEĆ");

    lv_obj_t *facts = ui_flex(card, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 12);
    lv_obj_set_style_margin_ver(facts, 10, 0);
    ui_page_device_link_icon = lv_image_create(facts);
    lv_obj_set_style_image_recolor_opa(ui_page_device_link_icon, LV_OPA_COVER, 0);
    ui_page_device_link_name = ui_label(facts, &ui_style_text);
    ui_page_device_link_detail = ui_label(facts, &ui_style_caption);
    lv_obj_set_style_text_letter_space(ui_page_device_link_detail, 1, 0);
    lv_obj_set_style_pad_bottom(ui_page_device_link_detail, 2, 0);

    lv_obj_t *right;
    ui_page_device_ip_row = ui_page_device_spec_row_create(card, "ADRES IP", &right);
    ui_page_device_ip_key = lv_obj_get_child(ui_page_device_ip_row, 0);
    ui_page_device_ip = ui_page_device_note(right, "");
    lv_obj_set_style_text_color(ui_page_device_ip, lv_color_hex(ui_skin->text), 0);

    lv_subject_add_observer_obj(ui_subjects.net, ui_page_device_link_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.uplink, ui_page_device_link_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.wifi_rssi, ui_page_device_link_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.ssid, ui_page_device_link_update_cb, card, NULL);
    lv_subject_add_observer_obj(ui_subjects.ip, ui_page_device_link_update_cb, card, NULL);
}

// ---- the restart, held so a touch on the way does not restart ----

static void ui_page_device_restart_cb(lv_event_t *event) {
    (void)event;
    lv_subject_set_int(ui_subjects.restart, 1);
}

static void ui_page_device_restart_create(lv_obj_t *parent) {
    lv_obj_t *restart =
        ui_flex(parent, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_align(restart, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_clickable(restart, true);
    lv_obj_set_style_border_width(restart, 1, 0);
    lv_obj_set_style_border_color(restart, lv_color_hex(ui_skin->muted), 0);
    lv_obj_set_style_border_opa(restart, LV_OPA_40, 0);
    lv_obj_set_style_border_color(restart, lv_color_hex(ui_skin->accent), LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(restart, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_radius(restart, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(restart, 22, 0);
    lv_obj_set_style_pad_ver(restart, 10, 0);
    ui_page_device_caption(restart, "URUCHOM PONOWNIE");
    lv_obj_add_event_cb(restart, ui_page_device_restart_cb, LV_EVENT_LONG_PRESSED, NULL);
}

// ---- the page ----

void ui_page_device_create(lv_obj_t *page) {
    lv_style_init(&ui_page_device_style_card);
    lv_style_set_bg_color(&ui_page_device_style_card, lv_color_hex(ui_skin->card));
    lv_style_set_bg_opa(&ui_page_device_style_card, LV_OPA_COVER);
    lv_style_set_radius(&ui_page_device_style_card, 26);
    lv_style_set_border_width(&ui_page_device_style_card, 1);
    lv_style_set_border_color(&ui_page_device_style_card, lv_color_hex(ui_skin->track));
    lv_style_set_border_opa(&ui_page_device_style_card, LV_OPA_40);
    lv_style_set_pad_all(&ui_page_device_style_card, 24);

    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(page, UI_PAD, 0);
    // Room for the dots of the pages
    lv_obj_set_style_pad_bottom(page, 40, 0);
    lv_obj_set_style_pad_row(page, UI_GAP, 0);

    ui_page_device_header_create(page);

    // The memory on the left, the processor and the network on the right
    lv_obj_t *body = ui_box(page);
    lv_obj_set_size(body, lv_pct(100), 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(body, UI_GAP, 0);
    ui_page_device_memory_card_create(body);
    lv_obj_t *side = ui_box(body);
    lv_obj_set_size(side, UI_PAGE_DEVICE_SIDE_W, lv_pct(100));
    lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(side, 16, 0);
    ui_page_device_cpu_card_create(side);
    ui_page_device_network_card_create(side);

    // The restart alone on the right
    lv_obj_t *foot = ui_box(page);
    lv_obj_set_size(foot, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(foot, 6, 0);
    ui_page_device_restart_create(foot);
}
