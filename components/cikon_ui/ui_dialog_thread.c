#include "ui_internal.h"

// The question before leaving the Thread network. The page blurs under it; a tap next to it or on
// Cancel closes it, Leave sets thread_leave to 1

static void ui_dialog_thread_close_cb(lv_event_t *event) {
    lv_obj_delete_async(lv_event_get_user_data(event));
}

static void ui_dialog_thread_leave_cb(lv_event_t *event) {
    lv_subject_set_int(ui_subjects.thread_leave, 1);
    lv_obj_delete_async(lv_event_get_user_data(event));
}

// A pill with a thin border in its colour, the border lights up while pressed
static lv_obj_t *ui_dialog_thread_button_create(lv_obj_t *parent, const char *text,
                                                uint32_t color) {
    lv_obj_t *button =
        ui_flex(parent, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_clickable(button, true);
    lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(button, 28, 0);
    lv_obj_set_style_pad_ver(button, 12, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(color), 0);
    lv_obj_set_style_border_opa(button, LV_OPA_40, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);
    ui_label_text(button, &ui_style_body_m, text);
    return button;
}

void ui_dialog_thread_open_cb(lv_event_t *event) {
    (void)event;
    lv_obj_t *overlay = ui_box(lv_layer_top());
    lv_obj_set_size(overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_30, 0);
    lv_obj_set_style_blur_backdrop(overlay, true, 0);
    lv_obj_set_style_blur_radius(overlay, 24, 0);
    lv_obj_add_event_cb(overlay, ui_dialog_thread_close_cb, LV_EVENT_CLICKED, overlay);

    lv_obj_t *box =
        ui_flex(overlay, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 14);
    lv_obj_add_style(box, &ui_style_sheet, 0);
    lv_obj_set_width(box, 500);
    lv_obj_center(box);
    lv_obj_set_clickable(box, true); // a tap on the dialog does not close it

    lv_obj_t *title = ui_label(box, &ui_style_bold);
    lv_label_bind_text(title, ui_subjects.thread_network, "Leave %s?");
    lv_obj_t *about = ui_label_text(box, &ui_style_body_m,
                                    "The device forgets the network and restarts. To join again "
                                    "it needs a commissioner.");
    lv_obj_set_width(about, lv_pct(100));
    lv_label_set_long_mode(about, LV_LABEL_LONG_MODE_WRAP);

    lv_obj_t *buttons = ui_flex(box, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, 14);
    lv_obj_set_width(buttons, lv_pct(100));
    lv_obj_set_style_margin_top(buttons, 18, 0);
    lv_obj_t *cancel = ui_dialog_thread_button_create(buttons, "Cancel", ui_skin->muted);
    lv_obj_add_event_cb(cancel, ui_dialog_thread_close_cb, LV_EVENT_CLICKED, overlay);
    lv_obj_t *leave = ui_dialog_thread_button_create(buttons, "Leave", ui_skin->bad);
    lv_obj_set_style_bg_color(leave, lv_color_hex(ui_skin->bad), 0);
    lv_obj_set_style_bg_opa(leave, LV_OPA_20, 0);
    lv_obj_set_style_text_color(lv_obj_get_child(leave, 0), lv_color_hex(ui_skin->bad), 0);
    lv_obj_add_event_cb(leave, ui_dialog_thread_leave_cb, LV_EVENT_CLICKED, overlay);
}
