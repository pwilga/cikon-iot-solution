#include <inttypes.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h" // IWYU pragma: keep - required before freertos/task.h
#include "freertos/task.h"
#include "soc/gpio_num.h"
// IWYU pragma: keep - SOC_RMT_SUPPORT_DMA is used in an #if, which IWYU can't see; dropping
// this header would silently take every strip down the SPI path.
#include "soc/soc_caps.h"

#if CONFIG_LIGHT_PERSIST_STATE
#include "nvs.h"
#endif

#include "light.h"
#include "light_internal.h"

#ifdef LIGHT_HAS_ADDRESSABLE
#include "led_strip.h"
#endif

#if LIGHT_EFFECTS_BUILD
#include "light_effects.h"
#endif

#define TAG "cikon:light"

#ifdef LIGHT_HAS_PWM
// Fewest duty bits the dimming curve still has room in - see where it is checked, in light_init.
#define LIGHT_PWM_MIN_RESOLUTION 10

// What the LEDC timer's source clock is taken to run at. Targets differ in what they offer and
// the driver picks for itself, so this is the slower candidate, which stays true either way.
#ifdef SOC_LEDC_SUPPORT_XTAL_CLOCK
#define LIGHT_LEDC_SOURCE_HZ 40000000UL
#else
#define LIGHT_LEDC_SOURCE_HZ 80000000UL
#endif

// The duty resolution the LEDC timer settled on, and the width every PWM channel is scaled to.
// Negotiated against CONFIG_LIGHT_PWM_FREQUENCY in light_init, before any channel is driven.
static ledc_timer_bit_t pwm_resolution = LEDC_TIMER_8_BIT;
#endif

#if CONFIG_LIGHT_PERSIST_STATE
// "on" is persisted but only conditionally restored (light_should_restore_on) - see
// light_restore_state.
typedef struct __attribute__((packed)) {
    uint8_t on;
    uint8_t color_mode;
    uint8_t val;
    uint8_t sat;
    uint16_t hue;
    uint16_t cct;
    // Zero in a build without effects. The layout is the same in both, so turning effects on
    // or off in a build keeps the saved color.
    // The effect by name, so adding or reordering effects keeps it; a name no longer in the
    // list comes back as solid. Fits the longest name, washing_machine
    char effect[16];
    uint8_t effect_speed;
    uint8_t effect_intensity;
    uint16_t hue2;
    uint8_t sat2;
    uint8_t val2;
} light_persist_entry_t;

#define LIGHT_NVS_NAMESPACE "light_state"

static light_persist_entry_t last_saved_state[LIGHT_COUNT];
static bool state_dirty = false;
#endif

static bool light_initialized = false;

// A strip's fourth byte is a white element with no cold or warm identity of its own. It answers
// as the cold one because that is the nearer of the two the outside world knows about: these
// strips ship neutral to cool, and the alternative would present a plain white as warm.
static bool light_strip_has_white(light_config_t *light) {
#ifdef LIGHT_HAS_ADDRESSABLE
    return light->is_addressable && light->has_white;
#else
    (void)light;
    return false;
#endif
}

static bool light_has_role(light_config_t *light, light_channel_role_t role) {
    for (uint8_t i = 0; i < light->channel_count; i++) {
        if (light->channels[i].role == role) {
            return true;
        }
    }
    return false;
}

// The effect catalogue lives here, not in light_effects.c: that file is compiled only when the
// effects engine is enabled, and HA discovery asks these questions in every build.
size_t light_effect_count(void) {
#if LIGHT_EFFECTS_BUILD
    return light_effect_table_size;
#else
    return 0;
#endif
}

const char *light_effect_name(size_t effect) {
#if LIGHT_EFFECTS_BUILD
    return effect < light_effect_table_size ? light_effect_table[effect].name : NULL;
#else
    (void)effect;
    return NULL;
#endif
}

// Case-insensitive lookup for the cmnd "effect" field; -1 when the name matches nothing.
int8_t light_effect_index(const char *name) {
#if LIGHT_EFFECTS_BUILD
    if (name) {
        for (size_t i = 0; i < light_effect_table_size; i++) {
            if (strcasecmp(name, light_effect_table[i].name) == 0) {
                return (int8_t)i;
            }
        }
    }
#else
    (void)name;
#endif
    return -1;
}

int8_t light_index_by_name(const char *name) {
    if (!name) {
        return -1;
    }
    for (int i = 0; i < LIGHT_COUNT; i++) {
        if (strcmp(lights[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

#ifdef LIGHT_HAS_ADDRESSABLE
// Pushes one finished pixel - gamma-corrected and dimmed already - into the strip buffer,
// dispatching to the has_white-aware led_strip call. w is ignored when has_white is false.
static void light_strip_write(led_strip_handle_t handle, uint16_t pixel_index, bool has_white,
                              light_pixel_t levels) {
    if (has_white) {
        led_strip_set_pixel_rgbw(handle, pixel_index, levels.r, levels.g, levels.b, levels.w);
    } else {
        led_strip_set_pixel(handle, pixel_index, levels.r, levels.g, levels.b);
    }
}

// Sets one pixel from a raw (full-output, pre-gamma) color: the output stage runs here, so
// effects can work in plain sRGB and never think about gamma or the brightness slider.
// Non-static: shared with light_effects.c.
void light_addressable_set_pixel(led_strip_handle_t handle, uint16_t pixel_index, bool has_white,
                                 light_color_t color, uint8_t brightness) {
    if (has_white) {
        color = light_color_extract_white(color);
    }
    light_strip_write(handle, pixel_index, has_white, light_color_to_pixel(color, brightness));
}

// led_strip has no "fill all pixels" of its own - only per-pixel set_pixel/set_pixel_rgbw. The
// output stage runs once here rather than per pixel, since every pixel gets the same color.
void light_addressable_fill(led_strip_handle_t handle, uint16_t count, bool has_white,
                            light_color_t color, uint8_t brightness) {
    if (has_white) {
        color = light_color_extract_white(color);
    }
    light_pixel_t levels = light_color_to_pixel(color, brightness);
    for (uint16_t pixel_index = 0; pixel_index < count; pixel_index++) {
        light_strip_write(handle, pixel_index, has_white, levels);
    }
}
#endif

// The light's color at full output - plain sRGB, before gamma and before the brightness slider,
// both of which light_color_to_pixel() applies where the value meets the hardware. Non-static:
// light_effects.c renders the solid (effect == NONE) case from this same source of truth.
light_color_t light_compute_color(light_config_t *light) {
    light_color_t color = {0};

    if (!light->on) {
        return color;
    }

    if (light->color_mode && light->has_color) {
        light_color_hsv_to_rgb(light->hue, light->sat, 100, &color.r, &color.g, &color.b);
    } else if (light->has_white) {
        if (light->has_cct) {
            // cct is the cool share, 0-100: splits full output between the two white channels.
            color.c = (uint8_t)(255 * light->cct / 100);
            color.w = (uint8_t)(255 - color.c);
        } else {
            color.c = color.w = 255;
        }
    }
    return color;
}

#ifdef LIGHT_HAS_ADDRESSABLE
// How long a strip's supply takes to come up once its relay closes
#define LIGHT_RELAY_POWER_UP_MS 50

// A strip's relay follows the light: its LEDs draw current even when dark, so off cuts the supply.
// Turning on from off waits for the supply, so the frame drawn next lands on powered LEDs.
// Returns true when it has just powered the strip up.
static bool light_relay_follow(light_config_t *light, bool was_on) {
    if (!light->is_addressable || light->relay_gpio < 0) {
        return false;
    }
    gpio_set_level(light->relay_gpio, light->on == light->relay_active_level ? 1 : 0);
    if (light->on && !was_on) {
        vTaskDelay(pdMS_TO_TICKS(LIGHT_RELAY_POWER_UP_MS));
        return true;
    }
    return false;
}

// When the supply has surely settled after a power-up
#define LIGHT_RELAY_REDRAW_MS 300

static void light_write_channels(light_config_t *light);

// The effects task redraws a strip every frame, so a frame lost to a supply still coming up is
// replaced by the next. Without it the strip gets one frame per change, so after a power-up it is
// sent once more.
static void light_relay_redraw(light_config_t *light, bool powered_up) {
#if LIGHT_EFFECTS_BUILD
    (void)light;
    (void)powered_up;
#else
    if (powered_up) {
        vTaskDelay(pdMS_TO_TICKS(LIGHT_RELAY_REDRAW_MS));
        light_write_channels(light);
    }
#endif
}
#endif

static void light_write_channels(light_config_t *light) {
    // Only two paths below want a color: the PWM channels, and a strip in a build with no effects
    // engine to render it. A relay reads light->on directly, and where the engine is compiled in
    // it owns the strip's rendering entirely.
#if defined(LIGHT_HAS_PWM) || (defined(LIGHT_HAS_ADDRESSABLE) && !LIGHT_EFFECTS_BUILD)
    light_color_t color = light_compute_color(light);
#endif
#ifdef LIGHT_HAS_PWM
    light_duty_t duty = light_color_to_duty(color, light->val, pwm_resolution);
#endif

    for (uint8_t i = 0; i < light->channel_count; i++) {
        if (light->channels[i].role == CH_SWITCH) {
            gpio_set_level(light->channels[i].gpio,
                           light->on == light->channels[i].active_level ? 1 : 0);
            continue;
        }

#ifdef LIGHT_HAS_ADDRESSABLE
        if (light->channels[i].role == CH_ADDRESSABLE) {
#if LIGHT_EFFECTS_BUILD
            // Rendering is owned exclusively by the effects task (single writer to
            // led_strip_handle_t - see light_effects.c). This function only updates state;
            // callers (light_apply/light_set_state) must call light_effects_notify() to
            // actually push a change to the strip - the task's own boot-time initial render
            // covers the very first state before it's ever notified.
#else
            if (light->addressable_handle) {
                // The raw color and the slider value, not `duty` - a strip has its own output
                // stage, which the fill runs once inside.
                light_addressable_fill(light->addressable_handle, light->channels[i].led_count,
                                       light->channels[i].has_white_channel, color, light->val);
                led_strip_refresh(light->addressable_handle);
            }
#endif
            continue;
        }
#endif

#ifdef LIGHT_HAS_PWM
        // `duty` is finished: gamma-corrected, dimmed and already scaled to pwm_resolution.
        uint32_t value = 0;
        switch (light->channels[i].role) {
        case CH_RED:
            value = duty.r;
            break;
        case CH_GREEN:
            value = duty.g;
            break;
        case CH_BLUE:
            value = duty.b;
            break;
        case CH_COLD_WHITE:
            value = duty.c;
            break;
        case CH_WARM_WHITE:
            value = duty.w;
            break;
        default:
            break;
        }
#if CONFIG_LIGHT_ENABLE_FADE
        ledc_set_fade_with_time(LEDC_LOW_SPEED_MODE, light->channels[i].ledc_ch, value,
                                CONFIG_LIGHT_FADE_TIME_MS);
        ledc_fade_start(LEDC_LOW_SPEED_MODE, light->channels[i].ledc_ch, LEDC_FADE_NO_WAIT);
#else
        ledc_set_duty(LEDC_LOW_SPEED_MODE, light->channels[i].ledc_ch, value);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, light->channels[i].ledc_ch);
#endif
#endif
    }
}

// LIGHT_COUNT itself stays private to the component, so callers outside it ask here.
size_t light_count(void) { return LIGHT_COUNT; }

// The one bounds check behind every index-taking entry point below.
static light_config_t *light_by_index(size_t index) {
    return index < light_count() ? &lights[index] : NULL;
}

const char *light_name(size_t index) {
    light_config_t *light = light_by_index(index);
    return light ? light->name : NULL;
}

bool light_get_caps(size_t index, light_caps_t *caps) {
    light_config_t *light = light_by_index(index);
    if (!light || !caps) {
        return false;
    }

    *caps = (light_caps_t){
        .is_switch = light->is_switch,
        .has_color = light->has_color,
        .has_cct = light->has_cct,
        .has_cold_white = light_has_role(light, CH_COLD_WHITE) || light_strip_has_white(light),
        .has_warm_white = light_has_role(light, CH_WARM_WHITE),
#ifdef LIGHT_HAS_ADDRESSABLE
        .has_effects = light->is_addressable && light_effect_count() > 0,
#else
        .has_effects = false,
#endif
    };
    return true;
}

bool light_get_state(size_t index, light_state_t *state) {
    light_config_t *light = light_by_index(index);
    if (!light || !state) {
        return false;
    }

    *state = (light_state_t){
        .on = light->on,
        .brightness = light->val,
        .cct = light->cct,
    };

#if defined(LIGHT_HAS_ADDRESSABLE) && LIGHT_EFFECTS_BUILD
    if (light->is_addressable && light_effect_count() > 0) {
        state->effect = light_effect_name(light->effect);
        state->effect_speed = light->effect_speed;
        state->effect_intensity = light->effect_intensity;
        state->hue2 = light->hue2;
        state->saturation2 = light->sat2;
        state->value2 = light->val2;
    }
#endif

    if (light->has_color) {
        state->hue = light->hue;
        state->saturation = light->sat;
        if (light->color_mode) {
            light_color_hsv_to_rgb(light->hue, light->sat, 100, &state->color.r, &state->color.g,
                                   &state->color.b);
        } else {
            // Not the RGBW/RGBCW output - an approximate warm<->cool tint from cct, so a
            // color-derived UI (HA's "template" schema carries no color_mode) stops painting
            // itself with the stale last color while white mode is active.
            uint16_t pct = light->has_cct ? light->cct : 50;
            state->color.r = (uint8_t)((255 * (100 - pct) + 220 * pct) / 100);
            state->color.g = (uint8_t)((180 * (100 - pct) + 230 * pct) / 100);
            state->color.b = (uint8_t)((107 * (100 - pct) + 255 * pct) / 100);
        }
    }

    if (!light->color_mode || !light->has_color) {
        light_color_t full = light_compute_color(light);
        state->color.c = full.c;
        state->color.w = full.w;
    }

    return true;
}

// Clamps to [min_val, max_val]. The main light's brightness (v) calls this with min_val=1:
// "on" true with every channel at 0 is an ambiguous state a slider dragged to the bottom can
// trigger, so it's floored just above off. Everything else (effect_speed/effect_intensity/
// val2/...) has no such ambiguity - 0 is a valid, meaningful value - and uses min_val=0.
static uint8_t light_clamp_range(int value, uint8_t min_val, uint8_t max_val) {
    if (value < min_val) {
        return min_val;
    }
    if (value > max_val) {
        return max_val;
    }
    return (uint8_t)value;
}

esp_err_t light_apply_change(size_t index, const light_state_change_t *change) {
    light_config_t *light = light_by_index(index);
    if (!light) {
        return ESP_ERR_NOT_FOUND;
    }
    if (!change) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint32_t fields = change->fields;
#ifdef LIGHT_HAS_ADDRESSABLE
    const bool was_on = light->on;
#endif
    // cct only means anything on a light that has a white channel to aim it at.
    const bool cct_wins = (fields & LIGHT_FIELD_CCT) && light->has_white;

    if (cct_wins) {
        light->cct = change->cct;
        light->color_mode = false;
    } else if (fields & (LIGHT_FIELD_HUE | LIGHT_FIELD_SATURATION)) {
        if (fields & LIGHT_FIELD_HUE) {
            light->hue = change->hue;
        }
        if (fields & LIGHT_FIELD_SATURATION) {
            light->sat = change->saturation;
        }
        light->color_mode = true;
    }

    if (fields & LIGHT_FIELD_BRIGHTNESS) {
        light->val = light_clamp_range(change->brightness, 1, 100);
    }

    if (fields & LIGHT_FIELD_ON) {
        light->on = change->on;
    } else if (cct_wins ||
               (fields & (LIGHT_FIELD_HUE | LIGHT_FIELD_SATURATION | LIGHT_FIELD_BRIGHTNESS))) {
        light->on = true;
    }

#if LIGHT_EFFECTS_BUILD
    if (light->is_addressable) {
        if ((fields & LIGHT_FIELD_EFFECT) && change->effect) {
            int8_t new_effect = light_effect_index(change->effect);
            if (new_effect >= 0) {
                if ((uint8_t)new_effect != light->effect) {
                    // Prevents stale state (e.g. android's bar position, fire's heat array)
                    // from leaking into whichever effect gets picked next.
                    light_effects_reset_state(light);
                }
                light->effect = (uint8_t)new_effect;
            } else {
                ESP_LOGW(TAG, "Unknown effect '%s'", change->effect);
            }
        }
        if (fields & LIGHT_FIELD_EFFECT_SPEED) {
            light->effect_speed = light_clamp_range(change->effect_speed, 0, 100);
        }
        if (fields & LIGHT_FIELD_EFFECT_INTENSITY) {
            light->effect_intensity = light_clamp_range(change->effect_intensity, 0, 100);
        }
        if (fields & LIGHT_FIELD_HUE2) {
            light->hue2 = change->hue2;
        }
        if (fields & LIGHT_FIELD_SATURATION2) {
            light->sat2 = change->saturation2;
        }
        if (fields & LIGHT_FIELD_BRIGHTNESS2) {
            light->val2 = light_clamp_range(change->brightness2, 0, 100);
        }
    }
#endif

#ifdef LIGHT_HAS_ADDRESSABLE
    bool powered_up = light_relay_follow(light, was_on);
#endif
    light_write_channels(light);
#ifdef LIGHT_HAS_ADDRESSABLE
    light_relay_redraw(light, powered_up);
#endif
#if LIGHT_EFFECTS_BUILD
    if (light->is_addressable) {
        light_effects_notify();
    }
#endif
#if CONFIG_LIGHT_PERSIST_STATE
    state_dirty = true;
#endif
    return ESP_OK;
}

esp_err_t light_set_on(size_t index, bool on) {
    light_state_change_t change = {.fields = LIGHT_FIELD_ON, .on = on};
    return light_apply_change(index, &change);
}

esp_err_t light_toggle(size_t index) {
    light_config_t *light = light_by_index(index);
    if (!light) {
        return ESP_ERR_NOT_FOUND;
    }
    return light_set_on(index, !light->on);
}

// Shared by next and random: the light's current effect, or -1 when it has none to change
static int light_current_effect(size_t index) {
#if LIGHT_EFFECTS_BUILD
    light_config_t *light = light_by_index(index);
    light_caps_t caps;
    if (!light || !light_get_caps(index, &caps) || !caps.has_effects || light_effect_count() < 2) {
        return -1;
    }
    return light->effect;
#else
    (void)index;
    return -1;
#endif
}

esp_err_t light_next_effect(size_t index) {
    const int current = light_current_effect(index);
    if (current < 0) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    const light_state_change_t change = {
        .fields = LIGHT_FIELD_EFFECT,
        .effect = light_effect_name((current + 1) % light_effect_count()),
    };
    return light_apply_change(index, &change);
}

esp_err_t light_random_effect(size_t index) {
    const int current = light_current_effect(index);
    if (current < 0) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    // Drawn from the others so every call changes what is shown
    const size_t other = esp_random() % (light_effect_count() - 1);
    const light_state_change_t change = {
        .fields = LIGHT_FIELD_EFFECT,
        .effect = light_effect_name(other >= (size_t)current ? other + 1 : other),
    };
    return light_apply_change(index, &change);
}

#if CONFIG_LIGHT_PERSIST_STATE
// Only restore on/off after a restart we triggered ourselves (cmnd restart, OTA, resetconf -
// all go through esp_safe_restart() -> esp_restart(), which reports as ESP_RST_SW on the next
// boot). Any other reset reason (power loss, brownout, panic, watchdog) leaves lights off,
// matching ESPHome's RESTORE_AND_OFF - color/brightness are restored either way, just not the
// on/off state itself.
static bool light_should_restore_on(void) { return esp_reset_reason() == ESP_RST_SW; }

void light_save_state(void) {
    if (!state_dirty) {
        return;
    }

    light_persist_entry_t current[LIGHT_COUNT] = {0};
    for (int i = 0; i < LIGHT_COUNT; i++) {
        current[i].on = lights[i].on;
        current[i].color_mode = lights[i].color_mode;
        current[i].val = lights[i].val;
        current[i].sat = lights[i].sat;
        current[i].hue = lights[i].hue;
        current[i].cct = lights[i].cct;
#if LIGHT_EFFECTS_BUILD
        strlcpy(current[i].effect, light_effect_name(lights[i].effect), sizeof(current[i].effect));
        current[i].effect_speed = lights[i].effect_speed;
        current[i].effect_intensity = lights[i].effect_intensity;
        current[i].hue2 = lights[i].hue2;
        current[i].sat2 = lights[i].sat2;
        current[i].val2 = lights[i].val2;
#endif
    }

    if (memcmp(current, last_saved_state, sizeof(current)) == 0) {
        return;
    }

    nvs_handle_t handle;
    if (nvs_open(LIGHT_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to open NVS for light state save");
        return;
    }
    if (nvs_set_blob(handle, "state", current, sizeof(current)) == ESP_OK &&
        nvs_commit(handle) == ESP_OK) {
        memcpy(last_saved_state, current, sizeof(current));
        state_dirty = false;
        ESP_LOGI(TAG, "Light state saved to NVS");
    } else {
        ESP_LOGW(TAG, "Failed to save light state to NVS");
    }
    nvs_close(handle);
}

// Must run before any LEDC/GPIO output setup below, so lights snap straight to their
// restored state instead of flashing defaults first (same reasoning as switch.c's restore
// ordering comment).
static void light_restore_state(void) {
    nvs_handle_t handle;
    if (nvs_open(LIGHT_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        ESP_LOGW(TAG, "Failed to open NVS for light state restore");
        return;
    }

    light_persist_entry_t saved[LIGHT_COUNT] = {0};
    size_t size = sizeof(saved);
    // The exact size, not just ESP_OK: nvs_get_blob only refuses a blob too big for the buffer,
    // and happily returns a shorter one with the rest left zeroed. A light added since the save
    // would then come back with val = 0 - lit according to its own state, emitting nothing. Any
    // change to the number of lights changes this size, so the whole saved state is dropped and
    // every light keeps the defaults set above.
    if (nvs_get_blob(handle, "state", saved, &size) == ESP_OK && size == sizeof(saved)) {
        bool restore_on = light_should_restore_on();
        for (int i = 0; i < LIGHT_COUNT; i++) {
            lights[i].color_mode = saved[i].color_mode;
            lights[i].val = saved[i].val;
            lights[i].sat = saved[i].sat;
            lights[i].hue = saved[i].hue;
            lights[i].cct = saved[i].cct;
#if LIGHT_EFFECTS_BUILD
            saved[i].effect[sizeof(saved[i].effect) - 1] = '\0';
            int8_t effect = light_effect_index(saved[i].effect);
            lights[i].effect = effect >= 0 ? (uint8_t)effect : LIGHT_EFFECT_NONE;
            lights[i].effect_speed = saved[i].effect_speed;
            lights[i].effect_intensity = saved[i].effect_intensity;
            lights[i].hue2 = saved[i].hue2;
            lights[i].sat2 = saved[i].sat2;
            lights[i].val2 = saved[i].val2;
#endif
            if (restore_on) {
                lights[i].on = saved[i].on;
            }
        }
        memcpy(last_saved_state, saved, sizeof(saved));
        ESP_LOGI(TAG, "Light state restored from NVS (on/off %s)",
                 restore_on ? "restored" : "left off");
    }
    nvs_close(handle);
}

#else

void light_save_state(void) {}

#endif

esp_err_t light_init(void) {

    if (light_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    light_color_init();

    // lights[] arrives from the generated table, which describes the wiring and nothing else.
    // What state each light starts in belongs here, and NVS overwrites it just below wherever a
    // saved state still applies.
    for (int i = 0; i < LIGHT_COUNT; i++) {
        light_config_t *light = &lights[i];

        light->val = 50;
        light->sat = 100;
        light->hue = 0;
        light->cct = 50;
        // White is the starting mode only where there is a cold/warm pair to mix, which is what
        // a lamp built around its whites has. A strip's single white element is somewhere its
        // color can be sent, not the reason it exists, so it starts on color.
        light->color_mode = light->has_color && !light->has_cct;
#if LIGHT_EFFECTS_BUILD
        // WLED's own DEFAULT_SPEED/DEFAULT_INTENSITY are 128/255 (~50%) - same proportion here.
        light->effect_speed = 50;
        light->effect_intensity = 50;
        // val2=0 (not just sat2=0) is required for a true default-black second color - see
        // light_internal.h.
        light->hue2 = 0;
        light->sat2 = 0;
        light->val2 = 0;
#endif
        ESP_LOGI(TAG, "Configured light %d '%s' (%d channel(s), color=%d white=%d cct=%d)", i,
                 light->name, light->channel_count, light->has_color, light->has_white,
                 light->has_cct);
    }

#if CONFIG_LIGHT_PERSIST_STATE
    light_restore_state();
#endif

#ifdef LIGHT_HAS_PWM
    // The widest duty the configured frequency allows, rather than a fixed width: a timer divides
    // its source clock by the duty steps, so the two trade against each other, and 20 kHz off
    // 80 MHz affords 11 bits where 40 kHz affords 10. The clock stays LEDC_AUTO_CLK below and is
    // assumed here at the slower of the candidates, since a resolution reachable off 40 MHz is
    // also reachable off 80 - the same assumption WLED makes (bus_manager.cpp, CLOCK_FREQUENCY).
    pwm_resolution =
        ledc_find_suitable_duty_resolution(LIGHT_LEDC_SOURCE_HZ, CONFIG_LIGHT_PWM_FREQUENCY);
    if (pwm_resolution > LIGHT_DUTY_MAX_RESOLUTION) {
        pwm_resolution = LIGHT_DUTY_MAX_RESOLUTION;
    }
    if (pwm_resolution == 0) {
        ESP_LOGE(TAG, "%" PRIu32 " Hz is not reachable from a %lu Hz clock",
                 (uint32_t)CONFIG_LIGHT_PWM_FREQUENCY, LIGHT_LEDC_SOURCE_HZ);
        return ESP_FAIL;
    }
    // The dimming curve spends the bottom of the slider on the lowest duty steps, so under ten
    // bits a 1% setting rounds to zero and the light goes dark instead of dim. Kconfig caps the
    // frequency at 40 kHz, which lands on ten, so this only fires if that range is widened.
    if (pwm_resolution < LIGHT_PWM_MIN_RESOLUTION) {
        ESP_LOGW(TAG,
                 "%u-bit duty at %" PRIu32 " Hz: the bottom of the brightness range will "
                 "round to off",
                 pwm_resolution, (uint32_t)CONFIG_LIGHT_PWM_FREQUENCY);
    }

    ledc_timer_config_t timer_config = {.speed_mode = LEDC_LOW_SPEED_MODE,
                                        .duty_resolution = pwm_resolution,
                                        .timer_num = LEDC_TIMER_0,
                                        .freq_hz = CONFIG_LIGHT_PWM_FREQUENCY,
                                        .clk_cfg = LEDC_AUTO_CLK};

    if (ledc_timer_config(&timer_config) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure LEDC timer");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "PWM: %" PRIu32 " Hz, %u-bit duty", (uint32_t)CONFIG_LIGHT_PWM_FREQUENCY,
             pwm_resolution);

#if CONFIG_LIGHT_ENABLE_FADE
    ledc_fade_func_install(0);
#endif
#endif

    for (int i = 0; i < LIGHT_COUNT; i++) {
        light_config_t *light = &lights[i];

        for (uint8_t c = 0; c < light->channel_count; c++) {
            if (light->channels[c].role == CH_SWITCH) {
                gpio_num_t gpio = light->channels[c].gpio;
                if (gpio_reset_pin(gpio) != ESP_OK ||
                    gpio_set_direction(gpio, GPIO_MODE_OUTPUT) != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to configure GPIO %d for light '%s'", gpio, light->name);
                }
                gpio_set_level(gpio, light->on == light->channels[c].active_level ? 1 : 0);
                continue;
            }

#ifdef LIGHT_HAS_ADDRESSABLE
            if (light->channels[c].role == CH_ADDRESSABLE) {
                led_strip_config_t strip_config = {
                    .strip_gpio_num = light->channels[c].gpio,
                    .max_leds = light->channels[c].led_count,
                    .led_model = light->channels[c].led_model,
                    .color_component_format = light->channels[c].led_color_format,
                    .flags = {.invert_out = false},
                };
                // Prefer RMT+DMA where the SoC supports it (S3/C3/C6/H2/P4): frees the SPI bus
                // entirely for other peripherals (e.g. W5500 ethernet on P4/S3), and gives the
                // same DMA-backed reliability as SPI without touching a scarce, single-device
                // bus. Classic ESP32/S2 have no RMT+DMA (SOC_RMT_SUPPORT_DMA is undefined for
                // them - confirmed in soc_caps.h), so their tiny RMT hardware memory block needs
                // interrupt-driven refills that WiFi can delay, corrupting colors - SPI+DMA is
                // the fallback there: real DMA on every ESP32 variant, whole frame streams via
                // one hardware transfer, no per-refresh CPU-timing dependency. Only the MOSI
                // line is used - clockless mode.
                //
                // NOTE: the RMT+DMA branch is untested on real hardware (only neocikon, a
                // classic ESP32 using the SPI branch, has been verified end-to-end so far).
                // Test on an actual S3/C3/C6/H2/P4 device with an addressable strip before
                // relying on it.
#if SOC_RMT_SUPPORT_DMA
                led_strip_rmt_config_t rmt_config = {.clk_src = RMT_CLK_SRC_DEFAULT,
                                                     .flags = {.with_dma = true}};
                esp_err_t addressable_err = led_strip_new_rmt_device(&strip_config, &rmt_config,
                                                                     &light->addressable_handle);
#else
                led_strip_spi_config_t spi_config = {.clk_src = SPI_CLK_SRC_DEFAULT,
                                                     .spi_bus = SPI2_HOST,
                                                     .flags = {.with_dma = true}};
                esp_err_t addressable_err = led_strip_new_spi_device(&strip_config, &spi_config,
                                                                     &light->addressable_handle);
#endif
                if (addressable_err != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to init addressable strip for light '%s' GPIO %d",
                             light->name, light->channels[c].gpio);
                }
                continue;
            }
#endif

#ifdef LIGHT_HAS_PWM
            ledc_channel_config_t ch_config = {.gpio_num = light->channels[c].gpio,
                                               .speed_mode = LEDC_LOW_SPEED_MODE,
                                               .channel = light->channels[c].ledc_ch,
                                               .timer_sel = LEDC_TIMER_0,
                                               .duty = 0,
                                               .hpoint = 0};
            if (ledc_channel_config(&ch_config) != ESP_OK) {
                ESP_LOGE(TAG, "Failed to configure LEDC channel for light '%s' GPIO %d",
                         light->name, light->channels[c].gpio);
            }
#endif
        }

#ifdef LIGHT_HAS_ADDRESSABLE
        bool powered_up = false;
        if (light->is_addressable && light->relay_gpio >= 0) {
            if (gpio_reset_pin(light->relay_gpio) != ESP_OK ||
                gpio_set_direction(light->relay_gpio, GPIO_MODE_OUTPUT) != ESP_OK) {
                ESP_LOGE(TAG, "Failed to configure relay GPIO %d for light '%s'", light->relay_gpio,
                         light->name);
            }
            powered_up = light_relay_follow(light, false);
        }
#endif
        light_write_channels(light);
#ifdef LIGHT_HAS_ADDRESSABLE
        light_relay_redraw(light, powered_up);
#endif
    }

#if LIGHT_EFFECTS_BUILD
    // Must run after the loop above, since it needs every addressable_handle already created.
    light_effects_task_start();
#endif

    light_initialized = true;
    return ESP_OK;
}

esp_err_t light_shutdown(void) {
    if (!light_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

#if LIGHT_EFFECTS_BUILD
    // Must run before the loop below deletes addressable_handle values, so the task never
    // touches a freed handle.
    light_effects_task_stop();
#endif

#if CONFIG_LIGHT_PERSIST_STATE
    light_save_state();
#endif

    for (int i = 0; i < LIGHT_COUNT; i++) {
#ifdef LIGHT_HAS_ADDRESSABLE
        if (lights[i].is_addressable && lights[i].addressable_handle) {
            led_strip_del(lights[i].addressable_handle);
            lights[i].addressable_handle = NULL;
        }
#endif
    }

#if defined(LIGHT_HAS_PWM) && CONFIG_LIGHT_ENABLE_FADE
    ledc_fade_func_uninstall();
#endif
    light_initialized = false;
    return ESP_OK;
}
