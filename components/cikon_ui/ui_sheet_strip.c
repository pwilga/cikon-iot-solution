#include <stdbool.h>
#include <stddef.h>

#include "ui_internal.h"

#define UI_STRIP_SHEET_W 600
#define UI_STRIP_SHEET_H 560

static lv_obj_t *ui_sheet_strip_overlay;
static bool ui_sheet_strip_closing;
static int32_t ui_sheet_strip_screen_w;

// The sheet slides in from the right while the area behind it dims
static void ui_sheet_strip_set(void *var, int32_t value) {
    lv_obj_t *overlay = var;
    int32_t shown = ui_sheet_strip_screen_w - UI_STRIP_SHEET_W - UI_PAD;
    lv_obj_set_x(lv_obj_get_child(overlay, 0),
                 ui_sheet_strip_screen_w - (ui_sheet_strip_screen_w - shown) * value / 1000);
    lv_obj_set_style_bg_opa(overlay, (lv_opa_t)(LV_OPA_50 * value / 1000), 0);
}

static void ui_sheet_strip_closed_cb(lv_anim_t *anim) {
    lv_obj_delete_async(anim->var);
    ui_sheet_strip_overlay = NULL;
    ui_sheet_strip_closing = false;
}

static void ui_sheet_strip_move(lv_obj_t *overlay, bool open) {
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, overlay);
    lv_anim_set_exec_cb(&anim, ui_sheet_strip_set);
    lv_anim_set_values(&anim, open ? 0 : 1000, open ? 1000 : 0);
    lv_anim_set_duration(&anim, 280);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    if (!open) {
        lv_anim_set_completed_cb(&anim, ui_sheet_strip_closed_cb);
    }
    lv_anim_start(&anim);
}

static void ui_sheet_strip_close_cb(lv_event_t *event) {
    (void)event;
    if (ui_sheet_strip_overlay == NULL || ui_sheet_strip_closing) {
        return;
    }
    ui_sheet_strip_closing = true;
    ui_sheet_strip_move(ui_sheet_strip_overlay, false);
}

static void ui_sheet_strip_power_cb(lv_event_t *event) {
    lv_subject_set_int(ui_subjects.strip,
                       lv_obj_has_state(lv_event_get_target_obj(event), LV_STATE_CHECKED));
}

static void ui_sheet_strip_color_cb(lv_event_t *event) {
    lv_obj_t *picked = lv_event_get_target_obj(event);
    lv_obj_t *row = lv_obj_get_parent(picked);
    for (int32_t i = 0; i < (int32_t)lv_obj_get_child_count(row); i++) {
        lv_obj_set_style_border_width(lv_obj_get_child(row, i), 0, 0);
    }
    lv_obj_set_style_border_width(picked, 4, 0);
    lv_obj_set_style_border_color(picked, lv_color_hex(ui_skin->text), 0);
}

// The list of the dropdown is made when it opens
static void ui_sheet_strip_list_cb(lv_event_t *event) {
    lv_obj_t *list = lv_dropdown_get_list(lv_event_get_target_obj(event));
    lv_obj_add_style(list, &ui_style_input, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_add_style(list, &ui_style_accent, LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(list, lv_color_black(), LV_PART_SELECTED | LV_STATE_CHECKED);
}

static void ui_sheet_strip_form_create(lv_obj_t *sheet) {
    static const int32_t cols[] = {LV_GRID_CONTENT, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const int32_t rows[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_CONTENT,
                                   LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
    static const char *const names[] = {"Jasność", "Temperatura", "Kolor", "Efekt"};
    static const uint32_t palette[] = {0xFFB547, 0xFF6B6B, 0x4DA3FF, 0x5CD68A, 0xC084FC};

    // A grid, so the controls line up in one column
    lv_obj_t *form = ui_box(sheet);
    lv_obj_set_size(form, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_grid_dsc_array(form, cols, rows);
    lv_obj_set_style_pad_row(form, 38, 0);
    lv_obj_set_style_pad_column(form, 32, 0);

    for (int32_t r = 0; r < 4; r++) {
        lv_obj_t *label = ui_label_text(form, &ui_style_muted, names[r]);
        lv_obj_set_grid_cell(label, LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, r, 1);
    }

    for (int32_t r = 0; r < 2; r++) {
        lv_obj_t *slider = lv_slider_create(form);
        lv_slider_set_value(slider, r == 0 ? 80 : 40, LV_ANIM_OFF);
        lv_obj_set_height(slider, 14);
        lv_obj_add_style(slider, &ui_style_track, LV_PART_MAIN);
        lv_obj_add_style(slider, &ui_style_accent, LV_PART_INDICATOR);
        lv_obj_add_style(slider, &ui_style_accent, LV_PART_KNOB);
        lv_obj_set_grid_cell(slider, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_CENTER, r, 1);
    }

    lv_obj_t *colors =
        ui_flex(form, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 18);
    for (size_t i = 0; i < sizeof(palette) / sizeof(palette[0]); i++) {
        lv_obj_t *dot = ui_box(colors);
        lv_obj_set_size(dot, 48, 48);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(palette[i]), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_add_event_cb(dot, ui_sheet_strip_color_cb, LV_EVENT_CLICKED, NULL);
        if (i == 0) {
            lv_obj_set_style_border_width(dot, 4, 0);
            lv_obj_set_style_border_color(dot, lv_color_hex(ui_skin->text), 0);
        }
    }
    lv_obj_set_grid_cell(colors, LV_GRID_ALIGN_START, 1, 1, LV_GRID_ALIGN_CENTER, 2, 1);

    lv_obj_t *effect = lv_dropdown_create(form);
    lv_dropdown_set_options(effect, "Statyczny\nOddychanie\nTęcza\nGonitwa");
    lv_obj_add_style(effect, &ui_style_input, 0);
    lv_obj_add_event_cb(effect, ui_sheet_strip_list_cb, LV_EVENT_READY, NULL);
    lv_obj_set_grid_cell(effect, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_CENTER, 3, 1);
}

void ui_sheet_strip_open_cb(lv_event_t *event) {
    (void)event;
    if (ui_sheet_strip_overlay != NULL) {
        return;
    }
    ui_sheet_strip_screen_w = lv_display_get_horizontal_resolution(lv_display_get_default());

    lv_obj_t *overlay = ui_box(lv_layer_top());
    ui_sheet_strip_overlay = overlay;
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_add_event_cb(overlay, ui_sheet_strip_close_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *sheet = ui_box(overlay);
    lv_obj_add_style(sheet, &ui_style_sheet, 0);
    lv_obj_set_size(sheet, UI_STRIP_SHEET_W, UI_STRIP_SHEET_H);
    lv_obj_set_y(sheet, 20);
    lv_obj_set_flex_flow(sheet, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(sheet, 36, 0);

    // Back and the name on the left, the switch on the right
    lv_obj_t *head = ui_box(sheet);
    lv_obj_set_size(head, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *title =
        ui_flex(head, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 20);
    lv_obj_t *back = ui_label_text(title, &ui_style_muted, LV_SYMBOL_LEFT);
    lv_obj_set_clickable(back, true);
    lv_obj_set_ext_click_area(back, 24);
    lv_obj_add_event_cb(back, ui_sheet_strip_close_cb, LV_EVENT_CLICKED, NULL);
    ui_label_text(title, &ui_style_bold, "Taśma LED");

    lv_obj_t *power = lv_switch_create(head);
    lv_obj_set_size(power, 84, 44);
    if (lv_subject_get_int(ui_subjects.strip) != 0) {
        lv_obj_add_state(power, LV_STATE_CHECKED);
    }
    lv_obj_add_style(power, &ui_style_track, LV_PART_MAIN);
    lv_obj_add_style(power, &ui_style_accent, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(power, ui_sheet_strip_power_cb, LV_EVENT_VALUE_CHANGED, NULL);

    ui_sheet_strip_form_create(sheet);

    ui_sheet_strip_set(overlay, 0);
    ui_sheet_strip_move(overlay, true);
}
