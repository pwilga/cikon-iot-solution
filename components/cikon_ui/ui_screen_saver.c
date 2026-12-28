#include <string.h>

#include "ui_internal.h"

// The large clock over the pages, in League Gothic: the date, the hours and the minutes, the
// temperature and the seconds. Each digit rolls to the next one like a counter, the dots of the
// colon pulse with the seconds and the colors follow the time of day, from sunrise and sunset.

#define UI_SCREEN_SAVER_IDLE_MS 30000
// Shorter than a second: only a finished roll takes the roller back to the middle copy of its
// digits, a roll cut short by the next one leaves it at the end, and the next digit spins round
#define UI_SCREEN_SAVER_DIGIT_ROLL_MS 800
#define UI_SCREEN_SAVER_COLON_PULSE_MS 400
#define UI_SCREEN_SAVER_COLON_WIDTH 72
#define UI_SCREEN_SAVER_COLON_DOT_SIZE 28
#define UI_SCREEN_SAVER_COLON_DOT_OFFSET 56 // from the middle of the digits, up and down
#define UI_SCREEN_SAVER_SECONDS_GAP 34      // between the minutes and the seconds
#define UI_SCREEN_SAVER_DATE_GAP 48         // between the date and the digits
#define UI_SCREEN_SAVER_DATE_LETTER_SPACE 6
#define UI_SCREEN_SAVER_RAISE 15            // the clock sits that much above the middle
#define UI_SCREEN_SAVER_DAWN_DUSK_MIN 15    // either side of sunrise and sunset
#define UI_SCREEN_SAVER_PALETTE_FADE_MIN 30 // one palette turns into the next

// League Gothic, drawn by tools/ui_fonts/make_fonts.py
extern const lv_font_t ui_font_clock_l; // digits
extern const lv_font_t ui_font_clock_m; // digits, the minus and the degree
extern const lv_font_t ui_font_clock_s; // digits, capitals with the Polish ones, the comma

typedef enum {
    UI_SCREEN_SAVER_DIGIT_HOURS_TENS,
    UI_SCREEN_SAVER_DIGIT_HOURS_ONES,
    UI_SCREEN_SAVER_DIGIT_MINUTES_TENS,
    UI_SCREEN_SAVER_DIGIT_MINUTES_ONES,
    UI_SCREEN_SAVER_DIGIT_SECONDS_TENS,
    UI_SCREEN_SAVER_DIGIT_SECONDS_ONES,
    UI_SCREEN_SAVER_DIGIT_COUNT,
} ui_screen_saver_digit_t;

typedef enum {
    UI_SCREEN_SAVER_COLOR_HOURS_MINUTES, // also the dots of the colon
    UI_SCREEN_SAVER_COLOR_SECONDS,
    UI_SCREEN_SAVER_COLOR_TEMP,
    UI_SCREEN_SAVER_COLOR_DATE,
    UI_SCREEN_SAVER_COLOR_COUNT,
} ui_screen_saver_color_t;

static const uint32_t ui_screen_saver_palette_dawn[UI_SCREEN_SAVER_COLOR_COUNT] = {
    [UI_SCREEN_SAVER_COLOR_HOURS_MINUTES] = 0xFFD9C2,
    [UI_SCREEN_SAVER_COLOR_SECONDS] = 0xFF8A6B,
    [UI_SCREEN_SAVER_COLOR_TEMP] = 0xC99A8A,
    [UI_SCREEN_SAVER_COLOR_DATE] = 0xB08A80,
};
static const uint32_t ui_screen_saver_palette_day[UI_SCREEN_SAVER_COLOR_COUNT] = {
    [UI_SCREEN_SAVER_COLOR_HOURS_MINUTES] = 0xE8EEF4,
    [UI_SCREEN_SAVER_COLOR_SECONDS] = 0xF5B342,
    [UI_SCREEN_SAVER_COLOR_TEMP] = 0x8C9BAC,
    [UI_SCREEN_SAVER_COLOR_DATE] = 0x8C9BAC,
};
static const uint32_t ui_screen_saver_palette_dusk[UI_SCREEN_SAVER_COLOR_COUNT] = {
    [UI_SCREEN_SAVER_COLOR_HOURS_MINUTES] = 0xFFC48A,
    [UI_SCREEN_SAVER_COLOR_SECONDS] = 0xB98CFF,
    [UI_SCREEN_SAVER_COLOR_TEMP] = 0xC79A7A,
    [UI_SCREEN_SAVER_COLOR_DATE] = 0xA88AA8,
};
static const uint32_t ui_screen_saver_palette_night[UI_SCREEN_SAVER_COLOR_COUNT] = {
    [UI_SCREEN_SAVER_COLOR_HOURS_MINUTES] = 0xB8742C,
    [UI_SCREEN_SAVER_COLOR_SECONDS] = 0xE09A3E,
    [UI_SCREEN_SAVER_COLOR_TEMP] = 0x6E5233,
    [UI_SCREEN_SAVER_COLOR_DATE] = 0x6E5233,
};

static lv_subject_t *ui_screen_saver_shown;
static lv_subject_t *ui_screen_saver_digit[UI_SCREEN_SAVER_DIGIT_COUNT];
static lv_subject_t *ui_screen_saver_colon_pulse;
static lv_subject_t *ui_screen_saver_date;
static lv_subject_t *ui_screen_saver_color[UI_SCREEN_SAVER_COLOR_COUNT];
static lv_style_transition_dsc_t ui_screen_saver_colon_pulse_transition;

static void ui_screen_saver_roller(lv_obj_t *parent, ui_screen_saver_digit_t digit) {
    // The values a digit can show, one per line: past the last one it rolls on to the first, not
    // back. The ones of the hours go by the hour, 0 to 23, so that 23 rolls on to 00 too.
    static const char *const values[UI_SCREEN_SAVER_DIGIT_COUNT] = {
        [UI_SCREEN_SAVER_DIGIT_HOURS_TENS] = "0\n1\n2",
        [UI_SCREEN_SAVER_DIGIT_HOURS_ONES] =
            "0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n0\n1\n2\n3\n4\n5\n6\n7\n8\n9\n0\n1\n2\n3",
        [UI_SCREEN_SAVER_DIGIT_MINUTES_TENS] = "0\n1\n2\n3\n4\n5",
        [UI_SCREEN_SAVER_DIGIT_MINUTES_ONES] = "0\n1\n2\n3\n4\n5\n6\n7\n8\n9",
        [UI_SCREEN_SAVER_DIGIT_SECONDS_TENS] = "0\n1\n2\n3\n4\n5",
        [UI_SCREEN_SAVER_DIGIT_SECONDS_ONES] = "0\n1\n2\n3\n4\n5\n6\n7\n8\n9",
    };
    bool seconds_digit = digit >= UI_SCREEN_SAVER_DIGIT_SECONDS_TENS;

    lv_obj_t *roller = lv_roller_create(parent);
    lv_obj_remove_style_all(roller);
    lv_obj_set_clickable(roller, false);
    lv_obj_set_style_text_font(roller, seconds_digit ? &ui_font_clock_m : &ui_font_clock_l, 0);
    lv_obj_set_style_text_align(roller, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_anim_duration(roller, UI_SCREEN_SAVER_DIGIT_ROLL_MS, 0);
    lv_roller_set_options(roller, values[digit], LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(roller, 1);
    lv_roller_bind_value(roller, ui_screen_saver_digit[digit]);
    // The digit in the middle, the selected one, takes the color of the roller
    ui_screen_saver_color_t color =
        seconds_digit ? UI_SCREEN_SAVER_COLOR_SECONDS : UI_SCREEN_SAVER_COLOR_HOURS_MINUTES;
    lv_obj_bind_style_prop(roller, LV_STYLE_TEXT_COLOR, 0, ui_screen_saver_color[color]);
}

static void ui_screen_saver_colon_dot(lv_obj_t *colon, int32_t y) {
    lv_obj_t *dot = ui_box(colon);
    lv_obj_set_clickable(dot, false);
    lv_obj_set_size(dot, UI_SCREEN_SAVER_COLON_DOT_SIZE, UI_SCREEN_SAVER_COLON_DOT_SIZE);
    lv_obj_align(dot, LV_ALIGN_CENTER, 0, y);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_20, LV_STATE_CHECKED);
    lv_obj_set_style_transition(dot, &ui_screen_saver_colon_pulse_transition, 0);
    lv_obj_bind_style_prop(dot, LV_STYLE_BG_COLOR, 0,
                           ui_screen_saver_color[UI_SCREEN_SAVER_COLOR_HOURS_MINUTES]);
    lv_obj_bind_checked(dot, ui_screen_saver_colon_pulse);
}

static void ui_screen_saver_subjects_init(void) {
    ui_screen_saver_shown = lv_subject_create(LV_SUBJECT_TYPE_INT);
    for (int i = 0; i < UI_SCREEN_SAVER_DIGIT_COUNT; i++) {
        ui_screen_saver_digit[i] = lv_subject_create(LV_SUBJECT_TYPE_INT);
    }
    ui_screen_saver_colon_pulse = lv_subject_create(LV_SUBJECT_TYPE_INT);
    ui_screen_saver_date = ui_string_subject(UI_PAGE_HOME_DATE_TEXT_SIZE);
    for (int i = 0; i < UI_SCREEN_SAVER_COLOR_COUNT; i++) {
        ui_screen_saver_color[i] = lv_subject_create(LV_SUBJECT_TYPE_COLOR);
        lv_subject_set_color(ui_screen_saver_color[i],
                             lv_color_hex(ui_screen_saver_palette_day[i]));
    }
}

void ui_screen_saver_create(void) {
    static const lv_style_prop_t colon_pulse_props[] = {LV_STYLE_BG_OPA, LV_STYLE_PROP_INV};
    lv_style_transition_dsc_init(&ui_screen_saver_colon_pulse_transition, colon_pulse_props,
                                 lv_anim_path_ease_in_out, UI_SCREEN_SAVER_COLON_PULSE_MS, 0, NULL);
    ui_screen_saver_subjects_init();

    // Over the sheets and the dialogs of the top layer too. The parts of the clock are not
    // clickable: a touch anywhere lands on the screen saver and closes it.
    lv_obj_t *saver = ui_box(lv_layer_sys());
    lv_obj_set_size(saver, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(saver, lv_color_hex(ui_skin->background), 0);
    lv_obj_set_style_bg_opa(saver, LV_OPA_COVER, 0);
    lv_obj_bind_bool(saver, ui_screen_saver_shown, ui_obj_set_shown);
    lv_obj_add_subject_set_int_event(saver, ui_screen_saver_shown, LV_EVENT_CLICKED, 0);

    lv_obj_t *column = ui_flex(saver, LV_FLEX_FLOW_COLUMN, LV_FLEX_ALIGN_START,
                               LV_FLEX_ALIGN_CENTER, UI_SCREEN_SAVER_DATE_GAP);
    lv_obj_set_clickable(column, false);
    lv_obj_align(column, LV_ALIGN_CENTER, 0, -UI_SCREEN_SAVER_RAISE);

    lv_obj_t *date = lv_label_create(column);
    lv_obj_set_style_text_font(date, &ui_font_clock_s, 0);
    lv_obj_set_style_text_letter_space(date, UI_SCREEN_SAVER_DATE_LETTER_SPACE, 0);
    lv_label_bind_text(date, ui_screen_saver_date, NULL);
    lv_obj_bind_style_prop(date, LV_STYLE_TEXT_COLOR, 0,
                           ui_screen_saver_color[UI_SCREEN_SAVER_COLOR_DATE]);

    lv_obj_t *row = ui_flex(column, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    lv_obj_set_clickable(row, false);
    ui_screen_saver_roller(row, UI_SCREEN_SAVER_DIGIT_HOURS_TENS);
    ui_screen_saver_roller(row, UI_SCREEN_SAVER_DIGIT_HOURS_ONES);

    int32_t digit_height = lv_font_get_line_height(&ui_font_clock_l);
    lv_obj_t *colon = ui_box(row);
    lv_obj_set_clickable(colon, false);
    lv_obj_set_size(colon, UI_SCREEN_SAVER_COLON_WIDTH, digit_height);
    ui_screen_saver_colon_dot(colon, -UI_SCREEN_SAVER_COLON_DOT_OFFSET);
    ui_screen_saver_colon_dot(colon, UI_SCREEN_SAVER_COLON_DOT_OFFSET);

    ui_screen_saver_roller(row, UI_SCREEN_SAVER_DIGIT_MINUTES_TENS);
    ui_screen_saver_roller(row, UI_SCREEN_SAVER_DIGIT_MINUTES_ONES);

    // The seconds at the foot of the digits. All the digits of the font are as wide.
    int32_t seconds_width = 2 * lv_font_get_glyph_width(&ui_font_clock_m, '0', '0');
    lv_obj_t *seconds = ui_box(row);
    lv_obj_set_clickable(seconds, false);
    lv_obj_set_size(seconds, seconds_width, digit_height);
    lv_obj_set_style_margin_left(seconds, UI_SCREEN_SAVER_SECONDS_GAP, 0);
    lv_obj_t *seconds_digits =
        ui_flex(seconds, LV_FLEX_FLOW_ROW, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, 0);
    lv_obj_set_clickable(seconds_digits, false);
    lv_obj_align(seconds_digits, LV_ALIGN_BOTTOM_LEFT, 0, 0);
    ui_screen_saver_roller(seconds_digits, UI_SCREEN_SAVER_DIGIT_SECONDS_TENS);
    ui_screen_saver_roller(seconds_digits, UI_SCREEN_SAVER_DIGIT_SECONDS_ONES);

    // The temperature above the seconds. A long one is wider than them and reaches to the right,
    // so it hangs on the screen saver: a parent clips what goes past its own area. The clock does
    // not move, its place is set once.
    lv_obj_t *temp = lv_label_create(saver);
    lv_obj_set_style_text_font(temp, &ui_font_clock_m, 0);
    lv_label_bind_text(temp, ui_subjects.temp, "%d°");
    lv_obj_bind_style_prop(temp, LV_STYLE_TEXT_COLOR, 0,
                           ui_screen_saver_color[UI_SCREEN_SAVER_COLOR_TEMP]);
    lv_obj_bind_bool(temp, ui_subjects.weather_ready, ui_obj_set_shown);
    lv_obj_align_to(temp, seconds, LV_ALIGN_TOP_LEFT, 0, 0);
}

// LVGL draws the text as it is. Each Polish letter is two bytes in UTF-8 and so is its capital.
static void ui_screen_saver_to_upper(char *text) {
    static const char *const polish[][2] = {
        {"ą", "Ą"}, {"ć", "Ć"}, {"ę", "Ę"}, {"ł", "Ł"}, {"ń", "Ń"},
        {"ó", "Ó"}, {"ś", "Ś"}, {"ź", "Ź"}, {"ż", "Ż"},
    };
    for (char *c = text; *c != '\0'; c++) {
        if (*c >= 'a' && *c <= 'z') {
            *c -= 'a' - 'A';
            continue;
        }
        for (size_t i = 0; i < sizeof(polish) / sizeof(polish[0]); i++) {
            if (memcmp(c, polish[i][0], 2) == 0) {
                memcpy(c, polish[i][1], 2);
                c++;
                break;
            }
        }
    }
}

// The palette holds at each step and turns into the one of the next step on the way to it
static void ui_screen_saver_set_colors(int32_t minute_of_day) {
    // Without the weather the sun rises at 7 and sets at 19
    int32_t sunrise = 7 * 60;
    int32_t sunset = 19 * 60;
    if (lv_subject_get_int(ui_subjects.weather_ready)) {
        sunrise = lv_subject_get_int(ui_subjects.sunrise);
        sunset = lv_subject_get_int(ui_subjects.sunset);
    }
    const int32_t dawn_dusk = UI_SCREEN_SAVER_DAWN_DUSK_MIN;
    const int32_t fade = UI_SCREEN_SAVER_PALETTE_FADE_MIN;
    const struct {
        int32_t minute_of_day;
        const uint32_t *palette;
    } steps[] = {
        {sunrise - dawn_dusk - fade, ui_screen_saver_palette_night},
        {sunrise - dawn_dusk, ui_screen_saver_palette_dawn},
        {sunrise + dawn_dusk, ui_screen_saver_palette_dawn},
        {sunrise + dawn_dusk + fade, ui_screen_saver_palette_day},
        {sunset - dawn_dusk - fade, ui_screen_saver_palette_day},
        {sunset - dawn_dusk, ui_screen_saver_palette_dusk},
        {sunset + dawn_dusk, ui_screen_saver_palette_dusk},
        {sunset + dawn_dusk + fade, ui_screen_saver_palette_night},
    };

    const uint32_t *from = ui_screen_saver_palette_night;
    const uint32_t *to = ui_screen_saver_palette_night;
    uint8_t mix = 0; // how far from `from` to `to`, 0 to 255
    for (size_t i = 0; i + 1 < sizeof(steps) / sizeof(steps[0]); i++) {
        int32_t start = steps[i].minute_of_day;
        int32_t end = steps[i + 1].minute_of_day;
        if (minute_of_day >= start && minute_of_day < end) {
            from = steps[i].palette;
            to = steps[i + 1].palette;
            mix = (minute_of_day - start) * 255 / (end - start);
            break;
        }
    }
    for (int i = 0; i < UI_SCREEN_SAVER_COLOR_COUNT; i++) {
        lv_color_t color = lv_color_mix(lv_color_hex(to[i]), lv_color_hex(from[i]), mix);
        lv_subject_set_color(ui_screen_saver_color[i], color);
    }
}

void ui_screen_saver_time_set(const struct tm *local) {
    const int32_t digits[UI_SCREEN_SAVER_DIGIT_COUNT] = {
        [UI_SCREEN_SAVER_DIGIT_HOURS_TENS] = local->tm_hour / 10,
        [UI_SCREEN_SAVER_DIGIT_HOURS_ONES] = local->tm_hour, // its line, the hour itself
        [UI_SCREEN_SAVER_DIGIT_MINUTES_TENS] = local->tm_min / 10,
        [UI_SCREEN_SAVER_DIGIT_MINUTES_ONES] = local->tm_min % 10,
        [UI_SCREEN_SAVER_DIGIT_SECONDS_TENS] = local->tm_sec / 10,
        [UI_SCREEN_SAVER_DIGIT_SECONDS_ONES] = local->tm_sec % 10,
    };
    for (int i = 0; i < UI_SCREEN_SAVER_DIGIT_COUNT; i++) {
        lv_subject_set_int(ui_screen_saver_digit[i], digits[i]);
    }
    lv_subject_set_int(ui_screen_saver_colon_pulse, local->tm_sec % 2);

    char date[UI_PAGE_HOME_DATE_TEXT_SIZE];
    ui_page_home_date_text(date, sizeof(date), local);
    ui_screen_saver_to_upper(date);
    ui_string_subject_set(ui_screen_saver_date, date);

    ui_screen_saver_set_colors(local->tm_hour * 60 + local->tm_min);
    lv_subject_set_int(ui_screen_saver_shown,
                       lv_display_get_inactive_time(NULL) >= UI_SCREEN_SAVER_IDLE_MS);
}
