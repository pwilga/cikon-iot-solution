#include <stdint.h>

#include "sdkconfig.h"
#include "ui_internal.h"

#define UI_PAGE_THREAD_NODE_W 190
#define UI_PAGE_THREAD_DOT 48
// The line of a link runs under the stops on both sides, up to a gap before their circles
#define UI_PAGE_THREAD_LINK_REACH ((UI_PAGE_THREAD_NODE_W - UI_PAGE_THREAD_DOT) / 2 - 17)
#define UI_PAGE_THREAD_DASH 8
#define UI_PAGE_THREAD_DASH_GAP 6

// Out of its network the stops of the Thread network grey and a link searches. The colours they
// grey from are normal styles too, a local one would win over the grey
static lv_style_t ui_page_thread_style_stop_dot, ui_page_thread_style_stop_icon,
    ui_page_thread_style_line, ui_page_thread_style_grey_dot, ui_page_thread_style_grey_icon,
    ui_page_thread_style_grey_name, ui_page_thread_style_grey_role, ui_page_thread_style_grey_line,
    ui_page_thread_style_searching;
// In the counters: a 0 steps back, a count of errors is red, a service that does not run dims
static lv_style_t ui_page_thread_style_zero, ui_page_thread_style_bad, ui_page_thread_style_dim;
// Keeps its place but does not show, what is under it stays where it is
static lv_style_t ui_page_thread_style_transparent;

// The columns of the tables keep their proportions whatever the numbers in them
static const int32_t ui_page_thread_ip_cols[] = {LV_GRID_FR(34), LV_GRID_FR(36), LV_GRID_FR(30),
                                                 LV_GRID_TEMPLATE_LAST};
static const int32_t ui_page_thread_halves[] = {LV_GRID_FR(1), LV_GRID_FR(1),
                                                LV_GRID_TEMPLATE_LAST};
static const int32_t ui_page_thread_rows_1[] = {LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
#if CONFIG_OPENTHREAD_BORDER_ROUTER
static const int32_t ui_page_thread_rs_cols[] = {LV_GRID_FR(22), LV_GRID_FR(26), LV_GRID_FR(26),
                                                 LV_GRID_FR(26), LV_GRID_TEMPLATE_LAST};
#endif
static const int32_t ui_page_thread_rows_2[] = {LV_GRID_CONTENT, LV_GRID_CONTENT,
                                                LV_GRID_TEMPLATE_LAST};
static const int32_t ui_page_thread_rows_3[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_CONTENT,
                                                LV_GRID_TEMPLATE_LAST};

static void ui_page_thread_styles_init(void) {
    lv_color_t thread = lv_color_hex(ui_skin->link_thread);
    lv_color_t track = lv_color_hex(ui_skin->track);
    lv_color_t muted = lv_color_hex(ui_skin->muted);

    lv_style_init(&ui_page_thread_style_stop_dot);
    lv_style_set_border_color(&ui_page_thread_style_stop_dot, thread);
    lv_style_set_bg_color(&ui_page_thread_style_stop_dot, thread);
    lv_style_set_bg_opa(&ui_page_thread_style_stop_dot, 36);

    lv_style_init(&ui_page_thread_style_stop_icon);
    lv_style_set_image_recolor(&ui_page_thread_style_stop_icon, thread);

    lv_style_init(&ui_page_thread_style_line);
    lv_style_set_line_color(&ui_page_thread_style_line, thread);

    lv_style_init(&ui_page_thread_style_grey_dot);
    lv_style_set_border_color(&ui_page_thread_style_grey_dot, track);
    lv_style_set_bg_color(&ui_page_thread_style_grey_dot, track);

    lv_style_init(&ui_page_thread_style_grey_icon);
    lv_style_set_image_recolor(&ui_page_thread_style_grey_icon, muted);
    lv_style_set_image_opa(&ui_page_thread_style_grey_icon, 115);

    lv_style_init(&ui_page_thread_style_grey_name);
    lv_style_set_text_color(&ui_page_thread_style_grey_name, muted);
    lv_style_set_text_opa(&ui_page_thread_style_grey_name, 153);

    lv_style_init(&ui_page_thread_style_grey_role);
    lv_style_set_text_color(&ui_page_thread_style_grey_role, muted);

    lv_style_init(&ui_page_thread_style_grey_line);
    lv_style_set_line_color(&ui_page_thread_style_grey_line, track);

    lv_style_init(&ui_page_thread_style_zero);
    lv_style_set_text_color(&ui_page_thread_style_zero, muted);
    lv_style_set_text_opa(&ui_page_thread_style_zero, 178);

    lv_style_init(&ui_page_thread_style_bad);
    lv_style_set_text_color(&ui_page_thread_style_bad, lv_color_hex(ui_skin->bad));

    lv_style_init(&ui_page_thread_style_dim);
    lv_style_set_opa(&ui_page_thread_style_dim, 115);

    lv_style_init(&ui_page_thread_style_transparent);
    lv_style_set_opa(&ui_page_thread_style_transparent, LV_OPA_TRANSP);

    lv_style_init(&ui_page_thread_style_searching);
    lv_style_set_line_dash_width(&ui_page_thread_style_searching, UI_PAGE_THREAD_DASH);
    lv_style_set_line_dash_gap(&ui_page_thread_style_searching, UI_PAGE_THREAD_DASH_GAP);
}

// A key and its value under the network name
static void ui_page_thread_fact_create(lv_obj_t *facts, const char *key, lv_subject_t *subject,
                                       const char *fmt) {
    lv_obj_t *fact = ui_flex(facts, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 7);
    lv_obj_t *label = ui_label_text(fact, &ui_style_label_s, key);
    lv_obj_set_style_text_opa(label, LV_OPA_80, 0);
    lv_obj_set_style_pad_bottom(label, 1, 0);
    lv_label_bind_text(ui_label(fact, &ui_style_label_l), subject, fmt);
}

// The network name with the badge, its numbers under it, the role on the right. Without a network
// only "Thread" and "Not joined"
static void ui_page_thread_header_create(lv_obj_t *body) {
    lv_subject_t *joined = ui_subjects.thread_joined;

    lv_obj_t *bar = ui_box(body);
    lv_obj_set_size(bar, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(bar, 6, 0);

    lv_obj_t *who = ui_flex(bar, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 2);
    lv_obj_t *title = ui_flex(who, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 10);
    lv_obj_t *network = ui_label(title, &ui_style_bold);
    lv_label_bind_text(network, ui_subjects.thread_network, NULL);
    lv_obj_bind_bool(network, joined, ui_obj_set_shown);
    lv_obj_t *thread = ui_label_text(title, &ui_style_bold, "Thread");
    lv_obj_bind_bool(thread, joined, lv_obj_set_hidden);
    lv_obj_t *badge = ui_label_text(title, &ui_style_label_s, "THREAD");
    lv_obj_set_style_text_color(badge, lv_color_hex(ui_skin->link_thread), 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(ui_skin->link_thread), 0);
    lv_obj_set_style_bg_opa(badge, 41, 0);
    lv_obj_set_style_radius(badge, 8, 0);
    lv_obj_set_style_pad_hor(badge, 9, 0);
    lv_obj_set_style_pad_ver(badge, 3, 0);
    lv_obj_set_style_margin_bottom(badge, 3, 0);
    lv_obj_bind_bool(badge, joined, ui_obj_set_shown);
    lv_obj_t *alone = ui_label_text(title, &ui_style_body_m, "Not joined");
    lv_obj_set_style_margin_bottom(alone, 3, 0);
    lv_obj_bind_bool(alone, joined, lv_obj_set_hidden);

    lv_obj_t *facts = ui_flex(who, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 22);
    lv_obj_set_style_margin_top(facts, 5, 0);
    // Without a network the numbers keep their place, the chain under them does not move
    lv_obj_bind_style(facts, &ui_page_thread_style_transparent, 0, joined, 0);
    ui_page_thread_fact_create(facts, "CHANNEL", ui_subjects.thread_channel, "%d");
    ui_page_thread_fact_create(facts, "PAN", ui_subjects.thread_panid, "0x%04x");
    ui_page_thread_fact_create(facts, "XPAN", ui_subjects.thread_xpan, NULL);
    ui_page_thread_fact_create(facts, "PARTITION", ui_subjects.thread_partition, "0x%08x");

    // Leaving the network on the right, before the role
    lv_obj_t *right = ui_flex(bar, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, 28);
    lv_obj_align(right, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_t *leave =
        ui_flex(right, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_clickable(leave, true);
    lv_obj_set_style_border_width(leave, 1, 0);
    lv_obj_set_style_border_color(leave, lv_color_hex(ui_skin->muted), 0);
    lv_obj_set_style_border_opa(leave, LV_OPA_40, 0);
    lv_obj_set_style_border_color(leave, lv_color_hex(ui_skin->accent), LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(leave, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_radius(leave, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(leave, 14, 0);
    lv_obj_set_style_pad_ver(leave, 9, 0);
    ui_label_text(leave, &ui_style_body_m, "Leave network");
    lv_obj_bind_bool(leave, joined, ui_obj_set_shown);
    lv_obj_add_event_cb(leave, ui_dialog_thread_open_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *role = ui_flex(right, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 2);
    ui_label_text(role, &ui_style_caption, "ROLE");
    lv_obj_t *role_name = ui_label(role, &ui_style_bold);
    lv_label_bind_text(role_name, ui_subjects.thread_role, NULL);
    lv_obj_bind_style(role_name, &ui_page_thread_style_grey_role, 0, ui_subjects.thread_attached,
                      0);

    // The role is as wide as the widest of the Thread roles, the button before it stays in place
    static const char *const roles[] = {"Disabled", "Detached", "Child", "Router", "Leader"};
    const lv_font_t *font = lv_obj_get_style_text_font(role_name, 0);
    int32_t letter_space = lv_obj_get_style_text_letter_space(role_name, 0);
    int32_t width = 0;
    for (size_t i = 0; i < sizeof(roles) / sizeof(roles[0]); i++) {
        lv_point_t size;
        lv_text_get_size(&size, roles[i], font, letter_space, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        width = LV_MAX(width, size.x);
    }
    lv_obj_set_width(role, width);
}

// A stop on the way: a circle with the icon, the name and a note under it
static lv_obj_t *ui_page_thread_node_create(lv_obj_t *chain, const lv_image_dsc_t *icon,
                                            const char *name) {
    lv_obj_t *node =
        ui_flex(chain, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 1);
    lv_obj_set_width(node, UI_PAGE_THREAD_NODE_W);

    lv_obj_t *dot = ui_box(node);
    lv_obj_set_size(dot, UI_PAGE_THREAD_DOT, UI_PAGE_THREAD_DOT);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 2, 0);
    lv_obj_set_style_margin_bottom(dot, 5, 0);
    lv_obj_t *image = lv_image_create(dot);
    lv_image_set_src(image, icon);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_center(image);

    ui_label_text(node, &ui_style_text, name);
    ui_label_text(node, &ui_style_body_s, "");
    return node;
}

// The label under the name of a stop
static lv_obj_t *ui_page_thread_node_note(lv_obj_t *node) { return lv_obj_get_child(node, 2); }

// The colour of a stop off the Thread network. This device is filled, the others only tinted
static void ui_page_thread_node_paint(lv_obj_t *node, uint32_t color, bool this_device) {
    lv_obj_t *dot = lv_obj_get_child(node, 0);
    lv_obj_set_style_border_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_color(dot, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(dot, this_device ? LV_OPA_COVER : 36, 0);
    lv_obj_set_style_image_recolor(lv_obj_get_child(dot, 0),
                                   lv_color_hex(this_device ? ui_skin->background : color), 0);
}

// A stop of the Thread network, tinted, grey while present is 0
static lv_obj_t *ui_page_thread_stop_create(lv_obj_t *chain, const lv_image_dsc_t *icon,
                                            const char *name, lv_subject_t *present) {
    lv_obj_t *node = ui_page_thread_node_create(chain, icon, name);

    lv_obj_t *dot = lv_obj_get_child(node, 0);
    lv_obj_add_style(dot, &ui_page_thread_style_stop_dot, 0);
    lv_obj_bind_style(dot, &ui_page_thread_style_grey_dot, 0, present, 0);
    lv_obj_t *image = lv_obj_get_child(dot, 0);
    lv_obj_add_style(image, &ui_page_thread_style_stop_icon, 0);
    lv_obj_bind_style(image, &ui_page_thread_style_grey_icon, 0, present, 0);
    lv_obj_bind_style(lv_obj_get_child(node, 1), &ui_page_thread_style_grey_name, 0, present, 0);
    return node;
}

static void ui_page_thread_link_size_cb(lv_event_t *event) {
    lv_event_set_ext_draw_size(event, UI_PAGE_THREAD_LINK_REACH);
}

// The line in the link's line colour, at the height of the circles. A dashed one starts with a
// whole dash; a moving one is shifted by the link's user data
static void ui_page_thread_link_draw_cb(lv_event_t *event) {
    lv_obj_t *link = lv_event_get_current_target_obj(event);
    lv_area_t area;
    lv_obj_get_coords(link, &area);
    int32_t y = area.y1 + UI_PAGE_THREAD_DOT / 2 - 1;
    int32_t x1 = area.x1 - UI_PAGE_THREAD_LINK_REACH;
    int32_t x2 = area.x2 + UI_PAGE_THREAD_LINK_REACH;

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.radius = 1;
    dsc.bg_color = lv_obj_get_style_line_color(link, LV_PART_MAIN);
    dsc.bg_opa = LV_OPA_MIX2(217, lv_obj_get_style_opa_recursive(link, LV_PART_MAIN));
    lv_layer_t *layer = lv_event_get_layer(event);

    int32_t dash = lv_obj_get_style_line_dash_width(link, LV_PART_MAIN);
    int32_t gap = lv_obj_get_style_line_dash_gap(link, LV_PART_MAIN);
    if (dash == 0 || gap == 0) {
        lv_area_t line = {x1, y, x2, y + 2};
        lv_draw_rect(layer, &dsc, &line);
        return;
    }

    int32_t period = dash + gap;
    int32_t shift = (int32_t)(intptr_t)lv_obj_get_user_data(link);
    if (shift == 0) {
        // Standing still it ends with a whole dash too
        x2 = x1 + (x2 - x1 + 1 + gap) / period * period - gap - 1;
    }
    for (int32_t x = x1 - period + shift; x <= x2; x += period) {
        lv_area_t piece = {LV_MAX(x, x1), y, LV_MIN(x + dash - 1, x2), y + 2};
        if (piece.x1 <= piece.x2) {
            lv_draw_rect(layer, &dsc, &piece);
        }
    }
}

// The dashes move only while the link is dashed, a solid line stands still
static void ui_page_thread_link_shift_cb(void *var, int32_t shift) {
    lv_obj_t *link = var;
    if (lv_obj_get_style_line_dash_width(link, LV_PART_MAIN) == 0) {
        shift = 0;
    }
    if ((intptr_t)lv_obj_get_user_data(link) != shift) {
        lv_obj_set_user_data(link, (void *)(intptr_t)shift);
        lv_obj_invalidate(link);
    }
}

// The link between two stops, a solid line in its line colour
static lv_obj_t *ui_page_thread_link_create(lv_obj_t *chain) {
    lv_obj_t *link = ui_box(chain);
    lv_obj_set_height(link, UI_PAGE_THREAD_DOT);
    lv_obj_set_flex_grow(link, 1);
    lv_obj_set_overflow_visible(link, true);
    lv_obj_add_event_cb(link, ui_page_thread_link_size_cb, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    lv_obj_add_event_cb(link, ui_page_thread_link_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    return link;
}

// A link in the Thread network
static lv_obj_t *ui_page_thread_link_thread_create(lv_obj_t *chain) {
    lv_obj_t *link = ui_page_thread_link_create(chain);
    lv_obj_add_style(link, &ui_page_thread_style_line, 0);
    return link;
}

// A label over the line of a link
static lv_obj_t *ui_page_thread_link_label(lv_obj_t *link) {
    lv_obj_t *label = ui_label(link, &ui_style_body_s);
    lv_obj_set_style_text_color(label, lv_color_hex(ui_skin->muted), 0);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 0);
    return label;
}

// While this device is out of its network the link searches: its dashes move and "Searching" is
// over it
static void ui_page_thread_link_searches(lv_obj_t *link) {
    lv_subject_t *attached = ui_subjects.thread_attached;
    lv_obj_bind_style(link, &ui_page_thread_style_searching, 0, attached, 0);

    // From 1: a shift of 0 is the dashes standing still
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, link);
    lv_anim_set_exec_cb(&anim, ui_page_thread_link_shift_cb);
    lv_anim_set_values(&anim, 1, UI_PAGE_THREAD_DASH + UI_PAGE_THREAD_DASH_GAP);
    lv_anim_set_duration(&anim, 700);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);

    lv_obj_t *searching = ui_page_thread_link_label(link);
    lv_label_set_text(searching, "Searching");
    lv_obj_set_style_text_color(searching, lv_color_hex(ui_skin->link_thread), 0);
    lv_obj_bind_bool(searching, attached, lv_obj_set_hidden);
}

// This device, with its name and its TX power, written into note when it is given
static lv_obj_t *ui_page_thread_self_create(lv_obj_t *chain, const lv_image_dsc_t *icon,
                                            const char *note) {
    lv_obj_t *self = ui_page_thread_node_create(chain, icon, "");
    ui_page_thread_node_paint(self, ui_skin->link_thread, true);
    lv_label_bind_text(lv_obj_get_child(self, 1), ui_subjects.device_name, NULL);
    lv_label_bind_text(ui_page_thread_node_note(self), ui_subjects.thread_tx_power, note);
    return self;
}

// The OMR prefix the network uses, shown while shown is 1
static void ui_page_thread_omr_create(lv_obj_t *label, lv_subject_t *shown) {
    lv_label_bind_text(label, ui_subjects.thread_omr, NULL);
    lv_obj_bind_bool(label, shown, ui_obj_set_shown);
}

#if CONFIG_OPENTHREAD_BORDER_ROUTER
// The OMR prefix under the name of the stop, in one line with "(own)" while it is this border
// router's own
static void ui_page_thread_omr_owner_create(lv_obj_t *node) {
    lv_obj_t *line = ui_flex(node, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 5);
    lv_obj_set_parent(ui_page_thread_node_note(node), line);
    ui_page_thread_omr_create(lv_obj_get_child(line, 0), ui_subjects.thread_attached);

    lv_obj_t *own = ui_label_text(line, &ui_style_body_s, "(own)");
    lv_obj_set_style_text_color(own, lv_color_hex(ui_skin->link_thread), 0);
    lv_obj_bind_bool(own, ui_subjects.thread_omr_own, ui_obj_set_shown);
}

// The link to the LAN and the LAN with the address of the device, shown while it is the LAN of the
// border router. While the uplink is down they dim, the icon is crossed out and "Disconnected"
// stands for the address
static void ui_page_thread_lan_create(lv_obj_t *chain, const lv_image_dsc_t *icon,
                                      const lv_image_dsc_t *icon_off, uint32_t color,
                                      const char *name, bool ethernet) {
    lv_subject_t *subject = ui_subjects.thread_ethernet;
    lv_subject_t *up = ui_subjects.uplink_up;
    lv_obj_set_bool_t show = ethernet ? ui_obj_set_shown : lv_obj_set_hidden;

    lv_obj_t *link = ui_page_thread_link_create(chain);
    lv_obj_set_style_line_color(link, lv_color_hex(color), 0);
    lv_obj_bind_style(link, &ui_page_thread_style_dim, 0, up, 0);
    lv_obj_bind_bool(link, subject, show);

    lv_obj_t *lan = ui_page_thread_node_create(chain, icon, name);
    ui_page_thread_node_paint(lan, color, false);
    lv_obj_t *dot = lv_obj_get_child(lan, 0);
    lv_obj_bind_style(dot, &ui_page_thread_style_dim, 0, up, 0);
    lv_obj_bind_bool(lv_obj_get_child(dot, 0), up, ui_obj_set_shown);
    lv_obj_t *off = lv_image_create(dot);
    lv_image_set_src(off, icon_off);
    lv_obj_set_style_image_recolor(off, lv_color_hex(ui_skin->muted), 0);
    lv_obj_set_style_image_recolor_opa(off, LV_OPA_COVER, 0);
    lv_obj_center(off);
    lv_obj_bind_bool(off, up, lv_obj_set_hidden);
    lv_obj_bind_style(lv_obj_get_child(lan, 1), &ui_page_thread_style_grey_name, 0, up, 0);

    lv_obj_t *ip = ui_page_thread_node_note(lan);
    lv_label_bind_text(ip, ui_subjects.ip, NULL);
    lv_obj_bind_bool(ip, up, ui_obj_set_shown);
    lv_obj_t *disconnected = ui_label_text(lan, &ui_style_body_s, "Disconnected");
    lv_obj_set_style_text_color(disconnected, lv_color_hex(ui_skin->muted), 0);
    lv_obj_bind_bool(disconnected, up, lv_obj_set_hidden);
    lv_obj_bind_bool(lan, subject, show);
}

// The Thread network, the link with what went out to the LAN and what came in, this border router
// and its LAN
static void ui_page_thread_route_create(lv_obj_t *chain) {
    lv_subject_t *attached = ui_subjects.thread_attached;

    lv_obj_t *mesh =
        ui_page_thread_stop_create(chain, &ui_icon_node_mesh, "Thread network", attached);
    ui_page_thread_omr_owner_create(mesh);

    lv_obj_t *link = ui_page_thread_link_thread_create(chain);
    ui_page_thread_link_searches(link);
    lv_obj_t *traffic = ui_page_thread_link_label(link);
    lv_label_bind_text(traffic, ui_subjects.thread_traffic, NULL);
    lv_obj_bind_bool(traffic, attached, ui_obj_set_shown);

    ui_page_thread_self_create(chain, &ui_icon_node_border_router, "Border router \xC2\xB7 %s");

    ui_page_thread_lan_create(chain, &ui_icon_node_ethernet, &ui_icon_node_ethernet_off,
                              ui_skin->link_ethernet, "Ethernet", true);
    ui_page_thread_lan_create(chain, &ui_icon_node_wifi, &ui_icon_node_wifi_off, ui_skin->link_wifi,
                              "Wi-Fi", false);
}
#else
// This device, the radio link to its parent, the parent, the way over the mesh and the border
// router. A child of the border router itself shows no parent, the border router says it is the
// parent; a router has no radio link to one. Without a border router its stop greys
static void ui_page_thread_route_create(lv_obj_t *chain) {
    lv_subject_t *attached = ui_subjects.thread_attached;
    lv_subject_t *br_present = ui_subjects.thread_br;
    lv_color_t muted = lv_color_hex(ui_skin->muted);

    ui_page_thread_self_create(chain, &ui_icon_node_device, NULL);

    lv_obj_t *radio = ui_page_thread_link_thread_create(chain);
    lv_obj_bind_bool(radio, ui_subjects.thread_radio, ui_obj_set_shown);
    ui_page_thread_link_searches(radio);
    lv_label_bind_text(ui_page_thread_link_label(radio), ui_subjects.thread_parent_rssi, NULL);

    lv_obj_t *parent = ui_page_thread_stop_create(chain, &ui_icon_node_router, "Parent", attached);
    lv_obj_bind_bool(parent, ui_subjects.thread_parent, ui_obj_set_shown);
    lv_obj_t *rloc16 = ui_page_thread_node_note(parent);
    lv_label_bind_text(rloc16, ui_subjects.thread_parent_rloc16, "RLOC16 %s");
    lv_obj_bind_bool(rloc16, attached, ui_obj_set_shown);

    lv_obj_t *mesh = ui_page_thread_link_thread_create(chain);
    lv_obj_set_style_line_dash_width(mesh, UI_PAGE_THREAD_DASH, 0);
    lv_obj_set_style_line_dash_gap(mesh, UI_PAGE_THREAD_DASH_GAP, 0);
    lv_obj_bind_style(mesh, &ui_page_thread_style_grey_line, 0, br_present, 0);
    lv_obj_bind_bool(mesh, ui_subjects.thread_mesh, ui_obj_set_shown);

    lv_obj_t *br =
        ui_page_thread_stop_create(chain, &ui_icon_node_border_router, "Border router", br_present);
    // The OMR prefix, in one line with "(parent)" while the border router is the parent. Without a
    // border router the whole line goes, "Not found" stands in its place
    lv_obj_t *line = ui_flex(br, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 5);
    lv_obj_set_parent(ui_page_thread_node_note(br), line);
    lv_obj_bind_bool(line, br_present, ui_obj_set_shown);
    ui_page_thread_omr_create(lv_obj_get_child(line, 0), br_present);
    lv_obj_t *is_parent = ui_label_text(line, &ui_style_body_s, "(parent)");
    lv_obj_set_style_text_color(is_parent, lv_color_hex(ui_skin->link_thread), 0);
    lv_obj_bind_bool(is_parent, ui_subjects.thread_mesh, lv_obj_set_hidden);
    lv_obj_t *none = ui_label_text(br, &ui_style_body_s, "Not found");
    lv_obj_set_style_text_color(none, muted, 0);
    lv_obj_bind_bool(none, ui_subjects.thread_no_br, ui_obj_set_shown);
}
#endif

// The way through the Thread network, its stops depend on what this device is
static void ui_page_thread_chain_create(lv_obj_t *body) {
    lv_obj_t *chain = ui_box(body);
    lv_obj_add_style(chain, &ui_style_card, 0);
    lv_obj_set_size(chain, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(chain, 14, 0);
    lv_obj_set_style_pad_bottom(chain, 12, 0);
    lv_obj_set_style_pad_hor(chain, 24, 0);
    lv_obj_set_flex_flow(chain, LV_FLEX_FLOW_ROW);

    ui_page_thread_route_create(chain);
}

// A line over a part of a card
static void ui_page_thread_rule(lv_obj_t *obj) {
    lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(ui_skin->track), 0);
}

// A key on the left, a line over it. Returns the row, its value goes on the right
static lv_obj_t *ui_page_thread_row_create(lv_obj_t *card, const char *key) {
    lv_obj_t *row =
        ui_flex(card, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_style_pad_ver(row, 7, 0);
    ui_page_thread_rule(row);
    ui_label_text(row, &ui_style_body_m, key);
    return row;
}

// A count in a label: dim while 0; red while not, when it counts errors
static void ui_page_thread_count_bind(lv_obj_t *label, lv_subject_t *subject, bool errors) {
    if (errors) {
        lv_obj_add_style(label, &ui_page_thread_style_bad, 0);
    }
    lv_label_bind_text(label, subject, "%d");
    lv_obj_bind_style(label, &ui_page_thread_style_zero, 0, subject, 0);
}

// A card under the chain, as tall as the others. A width of 0 takes what the others leave
static lv_obj_t *ui_page_thread_card_create(lv_obj_t *lower, int32_t width) {
    lv_obj_t *card =
        ui_flex(lower, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    lv_obj_add_style(card, &ui_style_card, 0);
    lv_obj_set_style_pad_hor(card, 22, 0);
    lv_obj_set_style_pad_ver(card, 16, 0);
    lv_obj_set_height(card, lv_pct(100));
    if (width > 0) {
        lv_obj_set_width(card, width);
    } else {
        lv_obj_set_flex_grow(card, 1);
    }
    return card;
}

// The title of a card or of a part of it, with room on the right for a note. Returns the row
static lv_obj_t *ui_page_thread_title_create(lv_obj_t *card, const lv_style_t *style,
                                             const char *caption) {
    lv_obj_t *title =
        ui_flex(card, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, 0);
    lv_obj_set_width(title, lv_pct(100));
    ui_label_text(title, style, caption);
    return title;
}

// A table whose columns keep their proportions
static lv_obj_t *ui_page_thread_table_create(lv_obj_t *card, const int32_t *cols,
                                             const int32_t *rows) {
    lv_obj_t *table = ui_box(card);
    lv_obj_set_size(table, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_grid_dsc_array(table, cols, rows);
    return table;
}

// A cell of a table: the first column on the left, the others on the right. The rows under the
// head have a line over them
static lv_obj_t *ui_page_thread_cell_create(lv_obj_t *table, uint8_t col, uint8_t row,
                                            const lv_style_t *style) {
    lv_obj_t *label = ui_label(table, style);
    lv_obj_set_grid_cell(label, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_CENTER, row, 1);
    lv_obj_set_style_text_align(label, col == 0 ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
    if (col > 0) {
        lv_obj_set_style_pad_left(label, 12, 0);
    }
    if (row == 0) {
        lv_obj_set_style_pad_bottom(label, 6, 0);
    } else {
        lv_obj_set_style_pad_ver(label, 7, 0);
        ui_page_thread_rule(label);
    }
    return label;
}

// A row of the radio card: the count, and its share of the frames sent when it has one. Returns
// the row
static lv_obj_t *ui_page_thread_radio_row(lv_obj_t *card, const char *key, lv_subject_t *count,
                                          lv_subject_t *share, bool errors) {
    lv_obj_t *row = ui_page_thread_row_create(card, key);
    lv_obj_t *value = ui_flex(row, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 5);
    ui_page_thread_count_bind(ui_label(value, &ui_style_label_l), count, errors);
    if (share) {
        lv_label_bind_text(ui_label(value, &ui_style_body_m), share, NULL);
    }
    return row;
}

// Frames on the air, as the 802.15.4 MAC counts them
static void ui_page_thread_radio_create(lv_obj_t *lower) {
    const ui_subjects_t *s = &ui_subjects;
    lv_obj_t *card = ui_page_thread_card_create(lower, 272);
    lv_obj_t *title = ui_page_thread_title_create(card, &ui_style_caption, "RADIO");
    lv_obj_set_style_margin_bottom(title, 6, 0);
    ui_label_text(title, &ui_style_body_m, "802.15.4 MAC");

    lv_obj_t *first = ui_page_thread_radio_row(card, "Frames sent", s->thread_mac_tx, NULL, false);
    lv_obj_set_style_border_width(first, 0, 0);
    ui_page_thread_radio_row(card, "Retries", s->thread_mac_retry, s->thread_mac_retry_pct, false);
    ui_page_thread_radio_row(card, "No ACK", s->thread_mac_no_ack, NULL, false);
    ui_page_thread_radio_row(card, "CCA failures", s->thread_mac_cca, s->thread_mac_cca_pct, false);
    ui_page_thread_radio_row(card, "Busy channel", s->thread_mac_busy, s->thread_mac_busy_pct,
                             false);
    ui_page_thread_radio_row(card, "Frames received", s->thread_mac_rx, NULL, false);
    ui_page_thread_radio_row(card, "FCS errors", s->thread_mac_fcs, NULL, true);
}

// One of the four numbers of the mesh, its name under it. Returns the row for the number
static lv_obj_t *ui_page_thread_stat_create(lv_obj_t *grid, uint8_t col, uint8_t row,
                                            const char *name) {
    lv_obj_t *stat =
        ui_flex(grid, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 1);
    lv_obj_set_grid_cell(stat, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_START, row, 1);
    lv_obj_set_style_pad_top(stat, 6, 0);
    lv_obj_set_style_pad_bottom(stat, 7, 0);
    ui_page_thread_rule(stat);
    lv_obj_t *number =
        ui_flex(stat, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 4);
    ui_label_text(stat, &ui_style_body_s, name);
    return number;
}

// A bar of the message buffers, 0 to 100
static lv_obj_t *ui_page_thread_bar_create(lv_obj_t *parent, lv_subject_t *subject, lv_opa_t opa) {
    lv_obj_t *bar = lv_bar_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, lv_pct(100), 10);
    lv_obj_set_style_radius(bar, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, 2, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(bar, lv_color_hex(ui_skin->link_thread), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, opa, LV_PART_INDICATOR);
    lv_bar_bind_value(bar, subject);
    return bar;
}

// The IP packets, what happened to this device in the mesh and its message buffers
static void ui_page_thread_stack_create(lv_obj_t *lower) {
    const ui_subjects_t *s = &ui_subjects;
    lv_obj_t *card = ui_page_thread_card_create(lower, 268);

    lv_obj_t *ip = ui_page_thread_table_create(card, ui_page_thread_ip_cols, ui_page_thread_rows_3);
    lv_label_set_text(ui_page_thread_cell_create(ip, 0, 0, &ui_style_caption), "IP");
    lv_label_set_text(ui_page_thread_cell_create(ip, 1, 0, &ui_style_body_s), "OK");
    lv_label_set_text(ui_page_thread_cell_create(ip, 2, 0, &ui_style_body_s), "ERR");
    lv_label_set_text(ui_page_thread_cell_create(ip, 0, 1, &ui_style_body_m), "TX");
    ui_page_thread_count_bind(ui_page_thread_cell_create(ip, 1, 1, &ui_style_label_l),
                              s->thread_ip_tx_ok, false);
    ui_page_thread_count_bind(ui_page_thread_cell_create(ip, 2, 1, &ui_style_label_l),
                              s->thread_ip_tx_fail, true);
    lv_label_set_text(ui_page_thread_cell_create(ip, 0, 2, &ui_style_body_m), "RX");
    ui_page_thread_count_bind(ui_page_thread_cell_create(ip, 1, 2, &ui_style_label_l),
                              s->thread_ip_rx_ok, false);
    ui_page_thread_count_bind(ui_page_thread_cell_create(ip, 2, 2, &ui_style_label_l),
                              s->thread_ip_rx_fail, true);

    lv_obj_t *mesh = ui_page_thread_title_create(card, &ui_style_label_s, "MESH");
    lv_obj_set_style_margin_top(mesh, 9, 0);
    lv_obj_set_style_margin_bottom(mesh, 3, 0);
    lv_obj_t *stats =
        ui_page_thread_table_create(card, ui_page_thread_halves, ui_page_thread_rows_2);
    lv_obj_set_style_pad_column(stats, 8, 0);
    ui_page_thread_count_bind(
        ui_label(ui_page_thread_stat_create(stats, 0, 0, "network lost"), &ui_style_label_l),
        s->thread_mle_detached, false);
    ui_page_thread_count_bind(
        ui_label(ui_page_thread_stat_create(stats, 1, 0, "partitions"), &ui_style_label_l),
        s->thread_mle_partitions, false);
    ui_page_thread_count_bind(
        ui_label(ui_page_thread_stat_create(stats, 0, 1, "parent changes"), &ui_style_label_l),
        s->thread_mle_parent_changes, false);
    lv_obj_t *roles = ui_page_thread_stat_create(stats, 1, 1, "router \xC2\xB7 leader");
    ui_page_thread_count_bind(ui_label(roles, &ui_style_label_l), s->thread_mle_router, false);
    ui_label_text(roles, &ui_style_body_m, "\xC2\xB7");
    ui_page_thread_count_bind(ui_label(roles, &ui_style_label_l), s->thread_mle_leader, false);

    lv_obj_t *buffers = ui_page_thread_title_create(card, &ui_style_label_s, "BUFFERS");
    lv_obj_set_style_margin_top(buffers, 9, 0);
    lv_obj_t *note =
        ui_flex(buffers, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 4);
    lv_label_bind_text(ui_label(note, &ui_style_label_l), s->thread_buffers_free, "%d");
    ui_label_text(note, &ui_style_body_s, "free \xC2\xB7 peak");
    lv_label_bind_text(ui_label(note, &ui_style_label_l), s->thread_buffers_peak, "%d");

    // The peak behind, what is taken now over it
    lv_obj_t *bars = ui_box(card);
    lv_obj_set_size(bars, lv_pct(100), 10);
    lv_obj_set_style_margin_top(bars, 8, 0);
    lv_obj_t *peak = ui_page_thread_bar_create(bars, s->thread_buffers_peak_pct, 77);
    lv_obj_set_style_bg_color(peak, lv_color_hex(ui_skin->track), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(peak, 153, LV_PART_MAIN);
    ui_page_thread_bar_create(bars, s->thread_buffers_used_pct, LV_OPA_COVER);
}

// A service of the network: its icon, its name and its state; it dims while it does not run
static void ui_page_thread_service_create(lv_obj_t *services, uint8_t col,
                                          const lv_image_dsc_t *icon, uint32_t color,
                                          const char *name, lv_subject_t *runs,
                                          lv_subject_t *state) {
    lv_obj_t *tile =
        ui_flex(services, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, 8);
    lv_obj_set_grid_cell(tile, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_style_pad_ver(tile, 7, 0);
    lv_obj_set_style_pad_hor(tile, 8, 0);
    lv_obj_set_style_radius(tile, 14, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(tile, 31, 0);
    lv_obj_bind_style(tile, &ui_page_thread_style_dim, 0, runs, 0);

    lv_obj_t *circle = ui_box(tile);
    lv_obj_set_size(circle, 36, 36);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(circle, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(circle, 56, 0);
    lv_obj_t *image = lv_image_create(circle);
    lv_image_set_src(image, icon);
    lv_obj_set_style_image_recolor(image, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
    lv_obj_center(image);

    lv_obj_t *text =
        ui_flex(tile, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    ui_label_text(text, &ui_style_label_l, name);
    lv_obj_t *sub = ui_label(text, &ui_style_body_s);
    lv_obj_set_style_text_color(sub, lv_color_hex(color), 0);
    lv_label_bind_text(sub, state, NULL);
}

#if CONFIG_OPENTHREAD_BORDER_ROUTER
// What went one way through the border router since the start: the bytes and the packets
static void ui_page_thread_traffic_create(lv_obj_t *traffic, uint8_t col, const char *direction,
                                          lv_subject_t *bytes, lv_subject_t *packets) {
    lv_obj_t *side =
        ui_flex(traffic, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 2);
    lv_obj_set_grid_cell(side, LV_GRID_ALIGN_STRETCH, col, 1, LV_GRID_ALIGN_START, 0, 1);
    ui_label_text(side, &ui_style_body_s, direction);
    lv_label_bind_text(ui_label(side, &ui_style_bold), bytes, NULL);
    lv_label_bind_text(ui_label(side, &ui_style_body_m), packets, "%d pkts");
}

// Its services, what went through it and its messages on the LAN
static void ui_page_thread_border_router_create(lv_obj_t *lower) {
    const ui_subjects_t *s = &ui_subjects;
    lv_obj_t *card = ui_page_thread_card_create(lower, 0);
    lv_obj_t *title = ui_page_thread_title_create(card, &ui_style_caption, "BORDER ROUTER");
    lv_obj_set_style_margin_bottom(title, 8, 0);
    lv_label_bind_text(ui_label(title, &ui_style_body_m), s->thread_lan_routers,
                       "Routers on the LAN: %d");

    lv_obj_t *services =
        ui_page_thread_table_create(card, ui_page_thread_halves, ui_page_thread_rows_1);
    lv_obj_set_style_pad_column(services, 8, 0);
    ui_page_thread_service_create(services, 0, &ui_icon_node_router, ui_skin->ceiling, "Routing",
                                  s->thread_routing, s->thread_routing_text);
    ui_page_thread_service_create(services, 1, &ui_icon_node_device, ui_skin->strip, "SRP",
                                  s->thread_srp, s->thread_srp_text);

    lv_obj_t *traffic =
        ui_page_thread_table_create(card, ui_page_thread_halves, ui_page_thread_rows_1);
    lv_obj_set_style_pad_column(traffic, 12, 0);
    lv_obj_set_style_margin_top(traffic, 10, 0);
    lv_obj_set_style_margin_bottom(traffic, 8, 0);
    lv_obj_set_style_pad_top(traffic, 8, 0);
    ui_page_thread_rule(traffic);
    ui_page_thread_traffic_create(traffic, 0, "IN \xE2\x86\x90 LAN", s->thread_in_bytes,
                                  s->thread_in_pkts);
    ui_page_thread_traffic_create(traffic, 1, "OUT \xE2\x86\x92 LAN", s->thread_out_bytes,
                                  s->thread_out_pkts);

    lv_obj_t *nd = ui_page_thread_table_create(card, ui_page_thread_rs_cols, ui_page_thread_rows_3);
    lv_label_set_text(ui_page_thread_cell_create(nd, 0, 0, &ui_style_body_s), "");
    lv_label_set_text(ui_page_thread_cell_create(nd, 1, 0, &ui_style_body_s), "IN");
    lv_label_set_text(ui_page_thread_cell_create(nd, 2, 0, &ui_style_body_s), "OUT");
    lv_label_set_text(ui_page_thread_cell_create(nd, 3, 0, &ui_style_body_s), "ERR");
    lv_subject_t *counts[2][3] = {
        {s->thread_ra_rx, s->thread_ra_tx, s->thread_ra_fail},
        {s->thread_rs_rx, s->thread_rs_tx, s->thread_rs_fail},
    };
    static const char *const names[] = {"RA", "RS"};
    for (uint8_t row = 0; row < 2; row++) {
        lv_label_set_text(ui_page_thread_cell_create(nd, 0, row + 1, &ui_style_body_m), names[row]);
        for (uint8_t col = 0; col < 3; col++) {
            ui_page_thread_count_bind(
                ui_page_thread_cell_create(nd, col + 1, row + 1, &ui_style_label_l),
                counts[row][col], col == 2);
        }
    }
}
#else
// A key on one line, its value under it, written into fmt when it is given. While present is 0 the
// key greys and the value does not show, the row keeps its place; without present it always shows
static void ui_page_thread_stacked_create(lv_obj_t *card, const char *key, lv_subject_t *value,
                                          const char *fmt, lv_subject_t *present) {
    lv_obj_t *row = ui_flex(card, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 1);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_style_pad_ver(row, 7, 0);
    ui_page_thread_rule(row);
    lv_obj_t *key_label = ui_label_text(row, &ui_style_body_m, key);
    lv_obj_t *value_label = ui_label(row, &ui_style_label_l);
    lv_label_bind_text(value_label, value, fmt);
    if (present) {
        lv_obj_bind_style(key_label, &ui_page_thread_style_grey_name, 0, present, 0);
        lv_obj_bind_style(value_label, &ui_page_thread_style_transparent, 0, present, 0);
    }
}

// What this device takes from the network: its name on the LAN through SRP, the internet
// through NAT64
static void ui_page_thread_network_services_create(lv_obj_t *lower) {
    const ui_subjects_t *s = &ui_subjects;
    lv_obj_t *card = ui_page_thread_card_create(lower, 0);
    lv_obj_t *title = ui_page_thread_title_create(card, &ui_style_caption, "NETWORK SERVICES");
    lv_obj_set_style_margin_bottom(title, 8, 0);

    lv_obj_t *services =
        ui_page_thread_table_create(card, ui_page_thread_halves, ui_page_thread_rows_1);
    lv_obj_set_style_pad_column(services, 8, 0);
    lv_obj_set_style_margin_bottom(services, 8, 0);
    ui_page_thread_service_create(services, 0, &ui_icon_node_device, ui_skin->strip, "SRP",
                                  s->thread_srp_client, s->thread_srp_client_text);
    ui_page_thread_service_create(services, 1, &ui_icon_node_internet, ui_skin->link_internet,
                                  "NAT64", s->thread_nat64, s->thread_nat64_text);

    ui_page_thread_stacked_create(card, "Name on the LAN", s->device_name, "%s.local", NULL);
    ui_page_thread_stacked_create(card, "Service", s->thread_srp_service, NULL, NULL);
    ui_page_thread_stacked_create(card, "SRP server", s->thread_srp_server, NULL,
                                  s->thread_srp_client);
    ui_page_thread_stacked_create(card, "NAT64 prefix", s->thread_nat64_prefix, NULL,
                                  s->thread_nat64);
}
#endif

// The counters under the chain, while there is a network
static void ui_page_thread_counters_create(lv_obj_t *body) {
    lv_obj_t *lower = ui_flex(body, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 16);
    lv_obj_set_width(lower, lv_pct(100));
    lv_obj_set_flex_grow(lower, 1);
    lv_obj_bind_bool(lower, ui_subjects.thread_joined, ui_obj_set_shown);

    ui_page_thread_radio_create(lower);
    ui_page_thread_stack_create(lower);
#if CONFIG_OPENTHREAD_BORDER_ROUTER
    ui_page_thread_border_router_create(lower);
#else
    ui_page_thread_network_services_create(lower);
#endif
}

// While this device has no network: what a commissioner needs to let it in. The device id is the
// PSKd it joins with
static void ui_page_thread_join_create(lv_obj_t *body) {
    lv_obj_t *card =
        ui_flex(body, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    lv_obj_add_style(card, &ui_style_card, 0);
    lv_obj_set_width(card, lv_pct(46));
    lv_obj_set_style_pad_hor(card, 22, 0);
    lv_obj_set_style_pad_ver(card, 16, 0);
    lv_obj_bind_bool(card, ui_subjects.thread_joined, lv_obj_set_hidden);

    ui_label_text(card, &ui_style_caption, "PSKD");
    lv_obj_t *pskd = ui_label(card, &ui_style_value);
    lv_label_bind_text(pskd, ui_subjects.device_id, NULL);
    lv_obj_set_style_text_letter_space(pskd, 3, 0);
    lv_obj_t *note = ui_label_text(card, &ui_style_body_m, "For the commissioner");
    lv_obj_set_style_margin_bottom(note, 14, 0);

    lv_label_bind_text(ui_label(ui_page_thread_row_create(card, "EUI-64"), &ui_style_label_l),
                       ui_subjects.thread_eui64, NULL);
}

// "Starting" fades and comes back while the device waits for its first state
static void ui_page_thread_breathe_cb(void *var, int32_t opa) {
    lv_obj_set_style_opa(var, (lv_opa_t)opa, 0);
}

void ui_page_thread_create(lv_obj_t *page) {
    ui_page_thread_styles_init();

    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(page, UI_PAD, 0);
    // Room for the dots of the pages
    lv_obj_set_style_pad_bottom(page, 40, 0);

    // Until the state is known only "Thread · Starting"
    lv_obj_t *starting =
        ui_flex(page, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, 10);
    lv_obj_set_style_pad_hor(starting, 6, 0);
    ui_label_text(starting, &ui_style_bold, "Thread");
    lv_obj_t *note = ui_label_text(starting, &ui_style_body_m, "Starting");
    lv_obj_set_style_margin_bottom(note, 3, 0);
    lv_obj_bind_bool(starting, ui_subjects.thread_known, lv_obj_set_hidden);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, note);
    lv_anim_set_exec_cb(&anim, ui_page_thread_breathe_cb);
    lv_anim_set_values(&anim, LV_OPA_COVER, LV_OPA_40);
    lv_anim_set_duration(&anim, 750);
    lv_anim_set_reverse_duration(&anim, 750);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);

    lv_obj_t *body =
        ui_flex(page, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 14);
    lv_obj_set_width(body, lv_pct(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_bind_bool(body, ui_subjects.thread_known, ui_obj_set_shown);

    ui_page_thread_header_create(body);
    ui_page_thread_chain_create(body);
    ui_page_thread_join_create(body);
    ui_page_thread_counters_create(body);
}
