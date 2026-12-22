#include <math.h>
#include <stddef.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h" // IWYU pragma: keep - required before freertos/task.h
#include "freertos/task.h"

#include "led_strip.h"

#include "light_effects.h"
#include "light_internal.h"

#define TAG "cikon:adapter:light:effects"
#define LIGHT_EFFECTS_STACK_SIZE 4096

static TaskHandle_t s_task_handle = NULL;

static void light_effects_render(light_config_t *light, uint32_t now_ms);

// Any strip that is on is redrawn every frame, solid too, as WLED does: a frame lost to a supply
// still coming up behind a relay is replaced by the next one. A strip that is off only needs a
// render on the next notify().
static bool light_effects_has_active_animation(void) {
    for (int i = 0; i < LIGHT_COUNT; i++) {
        if (lights[i].is_addressable && lights[i].on) {
            return true;
        }
    }
    return false;
}

static void light_effects_task(void *arg) {
    (void)arg;
    uint32_t now_ms;

    // Initial render covers the boot state (and any notify() calls made by light_apply()/
    // light_adapter_init() before this task existed, which were silently dropped) - without
    // this, a freshly configured strip would stay dark until the first cmnd arrives.
    now_ms = (uint32_t)(esp_timer_get_time() / 1000);
    for (int i = 0; i < LIGHT_COUNT; i++) {
        if (lights[i].is_addressable) {
            light_effects_render(&lights[i], now_ms);
        }
    }

    for (;;) {
        TickType_t timeout = light_effects_has_active_animation()
                                 ? pdMS_TO_TICKS(1000 / CONFIG_LIGHT_EFFECTS_FPS)
                                 : portMAX_DELAY;
        ulTaskNotifyTake(pdTRUE, timeout);

        now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        for (int i = 0; i < LIGHT_COUNT; i++) {
            if (lights[i].is_addressable) {
                light_effects_render(&lights[i], now_ms);
            }
        }
    }
}

static uint8_t light_effects_buffers[LIGHT_ADDRESSABLE_COUNT]
                                    [LIGHT_EFFECTS_PLANES * LIGHT_EFFECTS_MAX_LEDS];

void light_effects_reset_state(light_config_t *light) {
    uint8_t *buf = light->fx_state.buf;
    memset(&light->fx_state, 0, sizeof(light->fx_state));
    light->fx_state.buf = buf;
    if (buf) {
        memset(buf, 0, sizeof(light_effects_buffers[0]));
    }
}

void light_effects_task_start(void) {
    if (s_task_handle) {
        return;
    }

    int addressable = 0;
    for (int i = 0; i < LIGHT_COUNT; i++) {
        if (lights[i].is_addressable) {
            lights[i].fx_state.buf = light_effects_buffers[addressable++];
        }
    }
    if (addressable == 0) {
        return;
    }

    xTaskCreate(light_effects_task, "light_fx", LIGHT_EFFECTS_STACK_SIZE, NULL,
                CONFIG_LIGHT_EFFECTS_TASK_PRIORITY, &s_task_handle);
}

void light_effects_task_stop(void) {
    if (!s_task_handle) {
        return;
    }
    TaskHandle_t handle = s_task_handle;
    s_task_handle = NULL;
    vTaskDelete(handle);
}

void light_effects_notify(void) {
    if (s_task_handle) {
        xTaskNotifyGive(s_task_handle);
    }
}

// ============================================================================================
// Effects - add a new one here: write an effect_*() function, add one row to
// light_effect_table[] below (and a value in light_effect_t, light_effects.h). Nothing above
// this line needs to change.
// ============================================================================================

// Moves the effect's position on by the time since the previous frame times rate, so a speed
// change alters only the pace and the animation goes on from where it is. fx_state.data0 is the
// previous frame's time, fx_state.step the position. The time is capped so that after a pause
// (light off, the first frame of an effect) the animation resumes where it stood.
static uint32_t light_effects_advance(light_effect_state_t *st, uint32_t now_ms, uint32_t rate) {
    uint32_t dt = now_ms - st->data0;
    if (dt > 100) {
        dt = 100;
    }
    st->data0 = now_ms;
    st->step += dt * rate;
    return st->step;
}

// "solid" - static fill, no animation. Also the fallback for an unrecognized effect id.
static void effect_solid(light_config_t *light, uint32_t now_ms) {
    (void)now_ms;

    light_addressable_fill(light->addressable_handle, light->channels[0].led_count,
                           light->channels[0].has_white_channel, light_compute_color(light),
                           light->val);
}

// Square-wave brightness (WLED mode_blink_rainbow). Ignores the light's configured hue/sat -
// like WLED's rainbow variant, the "on" color rotates through the wheel instead.
static void effect_blink(light_config_t *light, uint32_t now_ms) {

    uint32_t cycle_ms = 200 + (uint32_t)(100 - light->effect_speed) * 18;
    // One cycle is 1 << 24 steps of the position
    uint32_t phase = light_effects_advance(&light->fx_state, now_ms, (1u << 24) / cycle_ms);
    uint8_t level = ((phase & 0xFFFFFF) < (1u << 23)) ? 100 : 0;
    uint16_t hue = (uint16_t)((now_ms / 20) % 360);
    light_color_t color = {0};

    // Square wave: the light's level while "on", fully dark otherwise.
    light_color_hsv_to_rgb(hue, 100, 100, &color.r, &color.g, &color.b);
    light_addressable_fill(light->addressable_handle, light->channels[0].led_count,
                           light->channels[0].has_white_channel, color,
                           (uint8_t)((light->val * level) / 100));
}

// Ported from WLED's mode_breath: eased pulse in the first quarter of the cycle, resting at a
// floor (never fully black) the rest of the time - not a plain sine over 0-100.
static void effect_breathe(light_config_t *light, uint32_t now_ms) {

    uint32_t period_ms = 900 + (uint32_t)(100 - light->effect_speed) * 60;
    // One cycle is 1 << 24 steps of the position
    uint32_t phase = light_effects_advance(&light->fx_state, now_ms, (1u << 24) / period_ms);
    float t = (float)(phase & 0xFFFFFF) / (float)(1u << 24); // 0..1 over one cycle
    float pulse_phase = t * 4.0f;                            // pulse occupies t in [0, 0.25)
    float shape = 0.0f;

    if (pulse_phase < 1.0f) {
        float triangle = (pulse_phase < 0.5f) ? (pulse_phase * 2.0f) : (2.0f - pulse_phase * 2.0f);
        shape = sinf(triangle * (float)M_PI / 2.0f); // eased rise/fall, 0..1
    }

    uint8_t lum = 30 + (uint8_t)(shape * 225.0f); // 30..255, never fully black
    light_color_t color = {0};
    light_color_hsv_to_rgb(light->hue, light->sat, 100, &color.r, &color.g, &color.b);

    // The breath envelope shapes the color itself, in plain sRGB (so it keeps its visible
    // floor); the light's own level is applied on top by the fill's output stage.
    color.r = (uint8_t)(((uint16_t)color.r * lum) / 255);
    color.g = (uint8_t)(((uint16_t)color.g * lum) / 255);
    color.b = (uint8_t)(((uint16_t)color.b * lum) / 255);
    light_addressable_fill(light->addressable_handle, light->channels[0].led_count,
                           light->channels[0].has_white_channel, color, light->val);
}

// Ported from WLED's mode_rainbow: the whole strip cycles through one hue over time (not a
// per-pixel gradient sweep). effect_speed (0-100 here) is rescaled to WLED's native 0-255
// speed range so the same "(speed>>2)+2" timing constant feels the same across the full
// slider, not capped at ~42% of WLED's max rate.
static void effect_rainbow(light_config_t *light, uint32_t now_ms) {

    uint16_t wled_speed = (uint16_t)light->effect_speed * 255 / 100;
    uint32_t counter =
        light_effects_advance(&light->fx_state, now_ms, (wled_speed >> 2) + 2) & 0xFFFF;
    uint16_t hue = (uint16_t)((counter >> 8) * 360 / 256);
    light_color_t color = {0};

    light_color_hsv_to_rgb(hue, 100, 100, &color.r, &color.g, &color.b);
    light_addressable_fill(light->addressable_handle, light->channels[0].led_count,
                           light->channels[0].has_white_channel, color, light->val);
}

// 8-bit sine: input 0-255 is one full cycle, output 0-255 centered on 128 (WLED/FastLED sin8).
static uint8_t sin8(uint8_t x) {
    return (uint8_t)(128.0f + 127.0f * sinf((float)x * (2.0f * (float)M_PI) / 256.0f));
}

// Ported 1:1 from WLED util.cpp: attack/hold/decay/hold triangle-ish square wave, x is 0-255.
static int8_t tristate_square8(uint8_t x, uint8_t pulsewidth, uint8_t attdec) {
    int8_t a = 127;
    if (x > 127) {
        a = -127;
        x -= 127;
    }
    if (x < attdec) {
        return (int8_t)((int16_t)x * a / attdec);
    } else if (x < pulsewidth - attdec) {
        return a;
    } else if (x < pulsewidth) {
        return (int8_t)((int16_t)(pulsewidth - x) * a / attdec);
    }
    return 0;
}

static uint8_t qadd8(uint8_t a, uint8_t b) {
    unsigned sum = (unsigned)a + b;
    return sum > 255 ? 255 : (uint8_t)sum;
}

static uint8_t qsub8(uint8_t a, uint8_t b) { return a > b ? (uint8_t)(a - b) : 0; }

// Ported from FastLED HeatColor(): black -> red -> yellow -> white, no palette involved.
static void heat_color(uint8_t temperature, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint8_t t192 = (uint8_t)(((uint16_t)temperature * 191) / 255);
    uint8_t heatramp = (uint8_t)((t192 & 0x3F) << 2);
    if (t192 & 0x80) {
        *r = 255;
        *g = 255;
        *b = heatramp;
    } else if (t192 & 0x40) {
        *r = 255;
        *g = heatramp;
        *b = 0;
    } else {
        *r = heatramp;
        *g = 0;
        *b = 0;
    }
}

// Rescales the 0-100 effect_speed/effect_intensity sliders to WLED's native 0-255 range, so
// ported WLED timing constants (e.g. "(speed>>2)+2") feel the same across the full slider.
static uint16_t light_effects_wled_scale(uint8_t value_0_100) {
    return (uint16_t)value_0_100 * 255 / 100;
}

// Linear interpolation from `a` (t=0) to `b` (t=255), per 8-bit channel.
static uint8_t lerp8(uint8_t a, uint8_t b, uint8_t t) {
    return (uint8_t)(a + (((int16_t)b - a) * t) / 255);
}

// The two colors of a two-color blend. Both, and the blend between them, stay in plain sRGB at
// full output; the light's own level reaches them once, per pixel, in the output stage. val2 is
// what separates the two levels, and it is a share of the main color rather than an absolute
// level, so dimming the light dims color2 with it (see light_internal.h for why
// hue2/sat2/val2 aren't inherently "background").
static void light_effects_blend_colors(const light_config_t *light, light_color_t *c1,
                                       light_color_t *c2) {
    light_color_hsv_to_rgb(light->hue, light->sat, 100, &c1->r, &c1->g, &c1->b);

    // val2 is baked into color2 as an sRGB level, which is exactly what it means: color2 sits
    // at that fraction of the main color, and the light's level then scales both together.
    light_color_hsv_to_rgb(light->hue2, light->sat2, light->val2, &c2->r, &c2->g, &c2->b);
}

// One pixel between color2 (level 0) and the main color (level 255)
static void light_effects_set_blend_pixel(light_config_t *light, uint16_t i, light_color_t c1,
                                          light_color_t c2, uint8_t level) {
    light_color_t color = {
        .r = lerp8(c2.r, c1.r, level),
        .g = lerp8(c2.g, c1.g, level),
        .b = lerp8(c2.b, c1.b, level),
    };
    light_addressable_set_pixel(light->addressable_handle, i, light->channels[0].has_white_channel,
                                color, light->val);
}

// Renders fx_state.buf as a two-color blend: per pixel, 0 picks color2 and 255 the main color.
static void light_effects_render_blend(light_config_t *light) {
    uint16_t led_count =
        light->channels[0].led_count; // addressable lights have exactly one channel
    const uint8_t *buf = light->fx_state.buf;
    uint16_t buf_led_count =
        led_count > LIGHT_EFFECTS_MAX_LEDS ? LIGHT_EFFECTS_MAX_LEDS : led_count;

    light_color_t c1, c2;
    light_effects_blend_colors(light, &c1, &c2);

    for (uint16_t i = 0; i < led_count; i++) {
        light_effects_set_blend_pixel(light, i, c1, c2, i < buf_led_count ? buf[i] : 0);
    }
}

// Ported from WLED's mode_washing_machine: waves rotate forward, pause, then reverse.
// Colored via a rainbow wheel (col -> hue), not the light's configured color - matches WLED,
// where this effect declares zero color slots and always renders through its built-in
// "Party" palette, ignoring segment color entirely (see FX.cpp mode_washing_machine /
// FX_fcn.cpp color_from_palette's mcol=3 bypass of the plain-color shortcut).
static void effect_washing_machine(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light->channels[0].led_count;
    bool has_white = light->channels[0].has_white_channel;
    int8_t speed = tristate_square8((uint8_t)((now_ms >> 7) & 0xFF), 90, 15);
    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    int32_t delta = ((int32_t)speed * 2048) / (int32_t)(512 - wled_speed);
    light->fx_state.step += (uint32_t)delta;

    uint8_t density = (uint8_t)(light->effect_intensity / 25 + 1);

    for (uint16_t i = 0; i < led_count; i++) {
        uint8_t phase = (uint8_t)((density * 255u * i / led_count) + (light->fx_state.step >> 7));
        uint8_t col = sin8(phase);
        light_color_t color = {0};
        light_color_hsv_to_rgb((uint16_t)(col * 360 / 255), 100, 100, &color.r, &color.g, &color.b);
        light_addressable_set_pixel(light->addressable_handle, i, has_white, color, light->val);
    }
}

// Ported 1:1 from WLED's mode_android: a colored bar grows, shrinks, and travels around the
// strip. fx_state.aux0 = bar start, aux1 = size<<1|shrinking, step = next update timestamp,
// data0 = free-running counter (WLED SEGENV.aux0/aux1/step/data equivalents).
static void effect_android(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light->channels[0].led_count;
    light_effect_state_t *st = &light->fx_state;
    uint16_t size = st->aux1 >> 1;
    bool shrinking = st->aux1 & 0x01;

    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    uint32_t interval_ms = 3 + ((8u * (uint32_t)(255 - wled_speed)) / led_count);
    uint16_t wled_intensity = light_effects_wled_scale(light->effect_intensity);
    uint16_t max_size = (uint16_t)((uint32_t)wled_intensity * led_count / 255);

    // On a long strip a step is shorter than a frame, so a frame takes every step that is due.
    // After a pause the steps start again from now instead of racing through the backlog.
    if ((int32_t)(now_ms - st->step) > 100) {
        st->step = now_ms;
    }
    while ((int32_t)(now_ms - st->step) >= 0) {
        st->step += interval_ms;

        if (size > max_size) {
            shrinking = true;
        } else if (size < 2) {
            shrinking = false;
        }

        if (!shrinking) {
            if ((st->data0 % 3) == 1) {
                st->aux0++;
            } else {
                size++;
            }
        } else {
            st->aux0++;
            if ((st->data0 % 3) != 1) {
                size--;
            }
        }
        st->aux1 = (uint16_t)((size << 1) | (shrinking ? 1 : 0));
        st->data0++;
        if (st->aux0 >= led_count) {
            st->aux0 = 0;
        }
    }

    // Writes lit/unlit state as a 0/255 buffer so light_effects_render_blend can draw it.
    uint16_t buf_led_count =
        led_count > LIGHT_EFFECTS_MAX_LEDS ? LIGHT_EFFECTS_MAX_LEDS : led_count;
    uint16_t start = st->aux0;
    uint16_t end = (uint16_t)((st->aux0 + size) % led_count);
    for (uint16_t i = 0; i < buf_led_count; i++) {
        bool lit = (start < end) ? (i >= start && i < end) : (i >= start || i < end);
        st->buf[i] = lit ? 255 : 0;
    }
    light_effects_render_blend(light);
}

// "Boost" (WLED SEGMENT.custom3) isn't part of the official speed/intensity API (see
// light_internal.h) - fixed at WLED's own default (DEFAULT_C3), tune here in code if needed.
#define FIRE_BOOST 16

// Ported from WLED's mode_fire_2012 (classic FastLED Fire2012, no 2D/virtual-strip handling -
// this project only drives 1D strips). fx_state.buf is the "heat" array, fx_state.step
// throttles the simulation step independently of render FPS (WLED's "it" / SEGENV.step).
static void effect_fire_2012(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light->channels[0].led_count;
    bool has_white = light->channels[0].has_white_channel;
    uint8_t *heat = light->fx_state.buf;
    uint16_t buf_led_count =
        led_count > LIGHT_EFFECTS_MAX_LEDS ? LIGHT_EFFECTS_MAX_LEDS : led_count;
    if (led_count > LIGHT_EFFECTS_MAX_LEDS) {
        ESP_LOGW(TAG, "fire_2012: led_count %u exceeds LIGHT_EFFECTS_MAX_LEDS %u, truncating",
                 led_count, (unsigned)LIGHT_EFFECTS_MAX_LEDS);
    }

    uint32_t it = now_ms >> 5;
    if (it != light->fx_state.step) {
        uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
        unsigned ignition = buf_led_count / 10 > 3 ? buf_led_count / 10 : 3;

        // Step 1: cool down every cell.
        for (uint16_t i = 0; i < buf_led_count; i++) {
            uint8_t cool =
                (uint8_t)(esp_random() % ((((20 + wled_speed / 3) * 16) / buf_led_count) + 2));
            uint8_t min_temp = (i < ignition) ? (uint8_t)((ignition - i) / 4 + 16) : 0;
            uint8_t temp = qsub8(heat[i], cool);
            heat[i] = temp < min_temp ? min_temp : temp;
        }

        // Step 2: heat drifts "up" the strip.
        for (int k = buf_led_count - 1; k > 1; k--) {
            heat[k] = (uint8_t)((heat[k - 1] + (heat[k - 2] << 1)) / 3);
        }

        // Step 3: random sparks near the base.
        uint16_t wled_intensity = light_effects_wled_scale(light->effect_intensity);
        if ((esp_random() % 256) <= wled_intensity) {
            unsigned y = esp_random() % ignition;
            uint8_t boost = (uint8_t)((17 + FIRE_BOOST) * (ignition - y / 2) / ignition);
            uint8_t lo = (uint8_t)(96 + 2 * boost);
            uint8_t hi = (uint8_t)(207 + boost);
            uint8_t spark = (uint8_t)(lo + (esp_random() % (unsigned)(hi - lo + 1)));
            heat[y] = qadd8(heat[y], spark);
        }

        light->fx_state.step = it;
    }

    // Step 4: heat -> color. The light's brightness is applied per pixel by
    // light_addressable_set_pixel, same as every other effect.
    for (uint16_t i = 0; i < led_count; i++) {
        light_color_t color = {0};
        if (i < buf_led_count) {
            heat_color(heat[i] > 240 ? 240 : heat[i], &color.r, &color.g, &color.b);
        }
        light_addressable_set_pixel(light->addressable_handle, i, has_white, color, light->val);
    }
}

// Inspired by WLED's mode_twinkle (FX.cpp:655-681), not a 1:1 port - WLED avoids a full
// per-pixel buffer (replays a PRNG sequence instead) specifically because it doesn't have one;
// this project already added fx_state.buf for Fire2012, so it's simpler to just track each
// pixel's brightness directly and fade it every frame.
static void effect_twinkle(light_config_t *light, uint32_t now_ms) {
    (void)now_ms;
    uint8_t *buf = light->fx_state.buf;
    uint16_t buf_led_count = light->channels[0].led_count > LIGHT_EFFECTS_MAX_LEDS
                                 ? LIGHT_EFFECTS_MAX_LEDS
                                 : light->channels[0].led_count;

    uint8_t fade_amount = (uint8_t)(4 + light->effect_speed / 4);
    for (uint16_t i = 0; i < buf_led_count; i++) {
        buf[i] = qsub8(buf[i], fade_amount);
    }

    uint8_t spawn_chance = (uint8_t)light_effects_wled_scale(light->effect_intensity);
    if ((esp_random() % 256) < spawn_chance) {
        buf[esp_random() % buf_led_count] = 255;
    }

    light_effects_render_blend(light);
}

// Inspired by WLED's mode_meteor (FX.cpp:2378-2441), classic (non-"smooth") variant - skips
// SEGMENT.check1/check3 (booleans outside the speed/intensity "official API", see
// light_internal.h). fx_state.buf is the per-pixel trail brightness (WLED's trail[]),
// fx_state.step accumulates the meteor head's position.
static void effect_meteor(light_config_t *light, uint32_t now_ms) {
    (void)now_ms;
    light_effect_state_t *st = &light->fx_state;
    uint8_t *trail = st->buf;
    uint16_t led_count = light->channels[0].led_count;
    uint16_t buf_led_count =
        led_count > LIGHT_EFFECTS_MAX_LEDS ? LIGHT_EFFECTS_MAX_LEDS : led_count;

    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    st->step += wled_speed + 1;
    uint16_t head = (uint16_t)(((uint32_t)st->step * buf_led_count) >> 16);

    uint8_t fade_amount = (uint8_t)(4 + (100 - light->effect_intensity) / 5);
    for (uint16_t i = 0; i < buf_led_count; i++) {
        trail[i] = qsub8(trail[i], fade_amount);
    }

    uint16_t meteor_size = buf_led_count / 20;
    if (meteor_size < 1) {
        meteor_size = 1;
    }
    for (uint16_t j = 0; j < meteor_size; j++) {
        trail[(head + j) % buf_led_count] = 255;
    }

    light_effects_render_blend(light);
}

// WLED's Rainbow palette (its palette 11), pre-corrected with an inverse gamma of 2.2 so it comes
// out looking like the original once the output stage applies gamma (WLED palettes.cpp,
// RainbowColors_gc22). This project's strip path applies the same 2.2 in light_color_to_pixel()
// and light_color_t is plain sRGB by definition, so the entries transfer verbatim as 0xRRGGBB.
//
// Not interchangeable with the hue sweep effect_rainbow does: this curve holds the secondary
// channels at 0xD5 rather than full, so its yellow lands near (211,174,0) where a plain HSV wheel
// gives (253,255,0). Visibly a different rainbow on a strip, which is why the table is here
// instead of another call to light_color_hsv_to_rgb.
//
// Note this is a palette a WLED user picks, not WLED's own default: setMode() falls back to
// palette 6 (Party) for any effect that declares no "pal" token, and Flow declares none.
static const uint32_t rainbow_palette[16] = {
    0xFF0000, 0xEB7000, 0xD59B00, 0xD5BA00, 0xD5D500, 0x9CEB00, 0x00FF00, 0x00EB70,
    0x00D59B, 0x009CD4, 0x0000FF, 0x7000EB, 0x9B00D5, 0xBA00BB, 0xD5009B, 0xEB0072,
};

// FastLED's ColorFromPalette for a 16-entry palette at full brightness, LINEARBLEND: the index's
// high nibble picks the entry and the low nibble blends it into the next one, wrapping 15 -> 0.
// That wrap is what WLED's `moving` argument selects, and the effect below passes it, so there is
// no no-wrap variant to carry here.
static light_color_t rainbow_at(uint8_t index) {
    uint8_t hi = index >> 4;
    uint8_t lo = index & 0x0F;
    uint32_t entry = rainbow_palette[hi];
    light_color_t color = {
        .r = (uint8_t)(entry >> 16),
        .g = (uint8_t)(entry >> 8),
        .b = (uint8_t)entry,
    };

    if (lo) {
        uint32_t next = rainbow_palette[(hi + 1) & 0x0F];
        uint8_t f2 = (uint8_t)(lo << 4);
        uint8_t f1 = (uint8_t)(255 - f2);
        color.r = (uint8_t)((((uint16_t)color.r * f1) >> 8) +
                            (((uint16_t)((next >> 16) & 0xFF) * f2) >> 8));
        color.g = (uint8_t)((((uint16_t)color.g * f1) >> 8) +
                            (((uint16_t)((next >> 8) & 0xFF) * f2) >> 8));
        color.b =
            (uint8_t)((((uint16_t)color.b * f1) >> 8) + (((uint16_t)(next & 0xFF) * f2) >> 8));
    }
    return color;
}

// Ported 1:1 from WLED's mode_flow: the strip is cut into zones, each zone carries one full pass
// through the palette, and neighbouring zones run in opposite directions - so the colors appear to
// flow out of and back into each other instead of marching one way. effect_intensity is the zone
// count (WLED labels that slider "Zones"); at effect_speed 0 the pattern stands still.
//
// Colored through the palette rather than the light's own hue, like effect_washing_machine above:
// Flow declares zero color slots and calls color_from_palette with mcol=255, which fails that
// function's `mcol < NUM_COLORS` test and so never takes its "return the segment color" shortcut
// (FX_fcn.cpp) - the palette is the only color source the effect has.
//
// The zone count deliberately overshoots the strip. WLED recomputes it to cover what the integer
// division truncated, adds two, and centers the result with an offset that comes out negative - so
// both ends are covered by zones starting outside the strip. Pixels that land outside are dropped
// rather than wrapped, because Segment::setPixelColor returns early for i < 0 and i >= length;
// that is what the skip below preserves.
static void effect_flow(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light->channels[0].led_count;
    bool has_white = light->channels[0].has_white_channel;

    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    uint32_t rate = wled_speed != 0 ? (wled_speed >> 2) + 1 : 0;
    uint32_t counter = light_effects_advance(&light->fx_state, now_ms, rate) >> 8;

    int max_zones = led_count / 6; // a zone needs about six LEDs before it reads as one
    int zones = (light_effects_wled_scale(light->effect_intensity) * max_zones) >> 8;
    if (zones & 0x01) {
        zones++; // even, so the alternating directions pair up
    }
    if (zones < 2) {
        zones = 2;
    }
    int zone_len = led_count / zones;
    if (zone_len < 1) {
        zone_len = 1; // a one-LED strip reaches this, where WLED would divide by zero
    }
    int required_zones = (led_count + zone_len - 1) / zone_len;
    zones = required_zones + 2;
    int offset = ((int)led_count - zones * zone_len) / 2;

    for (int z = 0; z < zones; z++) {
        int pos = offset + z * zone_len;
        for (int i = 0; i < zone_len; i++) {
            int led = (z & 0x01) ? i : (zone_len - 1) - i;
            if (pos + led < 0 || pos + led >= (int)led_count) {
                continue;
            }
            uint8_t color_index = (uint8_t)((uint32_t)(i * 255 / zone_len) - counter);
            light_addressable_set_pixel(light->addressable_handle, (uint16_t)(pos + led), has_white,
                                        rainbow_at(color_index), light->val);
        }
    }
}

// WLED hw_random8(lim): a random value below lim, 0 when lim is 0.
static uint8_t light_effects_random8(uint32_t lim) {
    return (uint8_t)(((esp_random() & 0xFF) * lim) >> 8);
}

// FastLED scale8, in the FASTLED_SCALE8_FIXED form WLED builds with.
static uint8_t light_effects_scale8(uint8_t i, uint8_t scale) {
    return (uint8_t)(((uint16_t)i * (1 + (uint16_t)scale)) >> 8);
}

// FastLED quadwave8: ease8InOutQuad(triwave8(in)).
static uint8_t light_effects_quadwave8(uint8_t in) {
    uint8_t tri = (uint8_t)(((in & 0x80) ? (uint8_t)(255 - in) : in) << 1);
    uint8_t j = (tri & 0x80) ? (uint8_t)(255 - tri) : tri;
    uint8_t jj2 = (uint8_t)(light_effects_scale8(j, j) << 1);
    return (tri & 0x80) ? (uint8_t)(255 - jj2) : jj2;
}

// WLED gamma8 at its default gamma of 2.2, as a table: a powf per LED and frame is too slow
// on a chip without an FPU, like the S2.
static const uint8_t light_effects_gamma_table[256] = {
    0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,   1,   1,   1,
    1,   1,   1,   1,   1,   1,   2,   2,   2,   2,   2,   2,   2,   3,   3,   3,   3,   3,   4,
    4,   4,   4,   5,   5,   5,   5,   6,   6,   6,   6,   7,   7,   7,   8,   8,   8,   9,   9,
    9,   10,  10,  11,  11,  11,  12,  12,  13,  13,  13,  14,  14,  15,  15,  16,  16,  17,  17,
    18,  18,  19,  19,  20,  20,  21,  22,  22,  23,  23,  24,  25,  25,  26,  26,  27,  28,  28,
    29,  30,  30,  31,  32,  33,  33,  34,  35,  35,  36,  37,  38,  39,  39,  40,  41,  42,  43,
    43,  44,  45,  46,  47,  48,  49,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,
    61,  62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  73,  74,  75,  76,  77,  78,  79,  81,
    82,  83,  84,  85,  87,  88,  89,  90,  91,  93,  94,  95,  97,  98,  99,  100, 102, 103, 105,
    106, 107, 109, 110, 111, 113, 114, 116, 117, 119, 120, 121, 123, 124, 126, 127, 129, 130, 132,
    133, 135, 137, 138, 140, 141, 143, 145, 146, 148, 149, 151, 153, 154, 156, 158, 159, 161, 163,
    165, 166, 168, 170, 172, 173, 175, 177, 179, 181, 182, 184, 186, 188, 190, 192, 194, 196, 197,
    199, 201, 203, 205, 207, 209, 211, 213, 215, 217, 219, 221, 223, 225, 227, 229, 231, 234, 236,
    238, 240, 242, 244, 246, 248, 251, 253, 255,
};

static uint16_t light_effects_buf_led_count(const light_config_t *light) {
    uint16_t led_count = light->channels[0].led_count;
    return led_count > LIGHT_EFFECTS_MAX_LEDS ? LIGHT_EFFECTS_MAX_LEDS : led_count;
}

// Ported from WLED's candle(true), mode_candle_multi: every LED flickers on its own, fading
// towards a random target and picking a new one once it gets there. Colored as WLED draws it with
// its Default palette, color 1 over color 2. Plane 0 is each LED's level, plane 1 its target and
// plane 2 its fade step (WLED's candleData, LED 0 kept like the others instead of in SEGENV);
// fx_state.data0 is the last update's time.
static void effect_candle_multi(light_config_t *light, uint32_t now_ms) {
    light_effect_state_t *st = &light->fx_state;
    uint16_t led_count = light_effects_buf_led_count(light);
    uint8_t *level = st->buf;
    uint8_t *target = st->buf + LIGHT_EFFECTS_MAX_LEDS;
    uint8_t *fade_step = st->buf + 2 * LIGHT_EFFECTS_MAX_LEDS;

    // WLED moves the flicker at its fixed 42 FPS (FRAMETIME_FIXED), which the speed steps
    // below are tuned for
    if (now_ms - st->data0 >= 1000 / 42) {
        st->data0 = now_ms;

        uint16_t valrange = light_effects_wled_scale(light->effect_intensity);
        uint16_t rndval = valrange >> 1;
        uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
        uint8_t speed_factor = 4;
        if (wled_speed > 252) {
            speed_factor = 1;
        } else if (wled_speed > 99) {
            speed_factor = 2;
        } else if (wled_speed > 49) {
            speed_factor = 3;
        }

        for (uint16_t i = 0; i < led_count; i++) {
            unsigned s = level[i];
            unsigned s_target = target[i];
            unsigned step = fade_step[i];
            if (step == 0) {
                s = 128;
                s_target = 130 + light_effects_random8(4);
                step = 1;
            }

            bool new_target = false;
            if (s_target > s) {
                s = qadd8((uint8_t)s, (uint8_t)step);
                new_target = s >= s_target;
            } else {
                s = qsub8((uint8_t)s, (uint8_t)step);
                new_target = s <= s_target;
            }

            if (new_target) {
                s_target = light_effects_random8(rndval) + light_effects_random8(rndval);
                if (s_target < (rndval >> 1)) {
                    s_target = (rndval >> 1) + light_effects_random8(rndval);
                }
                s_target += 255 - valrange;
                unsigned dif = s_target > s ? s_target - s : s - s_target;
                step = dif >> speed_factor;
                if (step == 0) {
                    step = 1;
                }
            }

            level[i] = (uint8_t)s;
            target[i] = (uint8_t)s_target;
            fade_step[i] = (uint8_t)step;
        }
    }

    light_effects_render_blend(light);
}

// Ported from WLED's mode_blends: every LED drifts towards its own moving spot on the palette, so
// the colors melt into one another. The palette is Rainbow, as in Flow. Planes 0-2 are each LED's
// current color; like WLED it keeps at most 255 and repeats them along a longer strip.
static void effect_blends(light_config_t *light, uint32_t now_ms) {
    light_effect_state_t *st = &light->fx_state;
    uint16_t led_count = light->channels[0].led_count;
    bool has_white = light->channels[0].has_white_channel;
    uint16_t pixel_len = light_effects_buf_led_count(light);
    if (pixel_len > 255) {
        pixel_len = 255;
    }
    if (pixel_len == 0) {
        return;
    }
    uint8_t *r = st->buf;
    uint8_t *g = st->buf + LIGHT_EFFECTS_MAX_LEDS;
    uint8_t *b = st->buf + 2 * LIGHT_EFFECTS_MAX_LEDS;

    uint8_t blend_speed =
        (uint8_t)(10 + light_effects_wled_scale(light->effect_intensity) * (128 - 10) / 255);
    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    uint32_t shift = light_effects_advance(st, now_ms, (wled_speed >> 3) + 1) >> 8;

    for (uint16_t i = 0; i < pixel_len; i++) {
        light_color_t pal =
            rainbow_at((uint8_t)(shift + light_effects_quadwave8((uint8_t)((i + 1) * 16))));
        r[i] = lerp8(r[i], pal.r, blend_speed);
        g[i] = lerp8(g[i], pal.g, blend_speed);
        b[i] = lerp8(b[i], pal.b, blend_speed);
        shift += 3;
    }

    for (uint16_t i = 0; i < led_count; i++) {
        uint16_t o = i % pixel_len;
        light_color_t color = {.r = r[o], .g = g[o], .b = b[o]};
        light_addressable_set_pixel(light->addressable_handle, i, has_white, color, light->val);
    }
}

// Ported from WLED's mode_fairytwinkle: every LED is lit and now and then fades out and back in on
// its own random timer. Colored as WLED draws it with its Default palette, color 1 over color 2,
// where WLED's per-LED palette pick has nothing to choose, so it is left out. Planes 0-1 are each
// LED's state start (WLED's Flasher.stateStart), plane 2 its duration in 100 ms and plane 3
// whether it is on.
static void effect_fairytwinkle(light_config_t *light, uint32_t now_ms) {
    light_effect_state_t *st = &light->fx_state;
    uint16_t led_count = light_effects_buf_led_count(light);
    uint8_t *start_lo = st->buf;
    uint8_t *start_hi = st->buf + LIGHT_EFFECTS_MAX_LEDS;
    uint8_t *dur = st->buf + 2 * LIGHT_EFFECTS_MAX_LEDS;
    uint8_t *on = st->buf + 3 * LIGHT_EFFECTS_MAX_LEDS;
    uint16_t now16 = (uint16_t)(now_ms & 0xFFFF);

    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    uint16_t wled_intensity = light_effects_wled_scale(light->effect_intensity);
    unsigned rise_fall = 400 + (255 - wled_speed) * 3;
    unsigned max_dur =
        rise_fall / 100 + ((255 - wled_intensity) >> 2) + 13 + ((255 - wled_intensity) >> 1);

    light_color_t c1, c2;
    light_effects_blend_colors(light, &c1, &c2);

    for (uint16_t f = 0; f < led_count; f++) {
        uint16_t start = (uint16_t)(start_lo[f] | (start_hi[f] << 8));
        uint16_t state_time = (uint16_t)(now16 - start);
        if (state_time > dur[f] * 100) {
            on[f] = !on[f];
            bool init = !dur[f];
            if (on[f]) {
                dur[f] = (uint8_t)(rise_fall / 100 + ((255 - wled_intensity) >> 2) +
                                   light_effects_random8(12 + ((255 - wled_intensity) >> 1)) + 1);
            } else {
                dur[f] = (uint8_t)(rise_fall / 100 +
                                   light_effects_random8(3 + ((255 - wled_speed) >> 6)) + 1);
            }
            start = now16;
            state_time = 0;
            if (init) {
                start -= rise_fall; // start lit
                dur[f] = (uint8_t)(rise_fall / 100 +
                                   light_effects_random8(12 + ((255 - wled_intensity) >> 1)) + 5);
                state_time = rise_fall;
            }
            start_lo[f] = (uint8_t)start;
            start_hi[f] = (uint8_t)(start >> 8);
        }
        if (on[f] && dur[f] > max_dur) {
            dur[f] = (uint8_t)max_dur; // react quicker to an intensity change
        }
        if (state_time > rise_fall) {
            state_time = rise_fall;
        }
        uint8_t fadeprog = (uint8_t)(255 - (state_time * 255) / rise_fall);
        uint8_t bri = on[f] ? (uint8_t)(255 - light_effects_gamma_table[fadeprog])
                            : light_effects_gamma_table[fadeprog];
        light_effects_set_blend_pixel(light, f, c1, c2, bri);
    }
}

// Ported from WLED's mode_palette for one 1D strip, with WLED's defaults for what lies outside
// speed and intensity: rotation 0, the shift animated, the rotation still, square. That leaves a
// straight sweep along the strip, and with WLED's Default palette its colors come from the HSV
// wheel (Segment::color_wheel). Speed is the pace of the shift; intensity is the size, showing
// part of the wheel below the middle of the slider and several wheels above it.
static void effect_palette(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light->channels[0].led_count;
    bool has_white = light->channels[0].has_white_channel;
    int size = light_effects_wled_scale(light->effect_intensity);
    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    int offset =
        (int)((light_effects_advance(&light->fx_state, now_ms, (wled_speed >> 3) + 1) & 0xFFFF) >>
              8);
    int max_x = led_count > 1 ? led_count - 1 : 1;

    for (uint16_t x = 0; x < led_count; x++) {
        int color_index = x * 255 / max_x;
        if (size <= 128) {
            color_index = (color_index * size) / 128;
        } else {
            color_index = ((size - 112) * color_index) / 16;
        }
        color_index -= offset;
        light_color_t color = {0};
        light_color_hsv_to_rgb((uint16_t)((uint8_t)color_index * 360 / 256), 100, 100, &color.r,
                               &color.g, &color.b);
        light_addressable_set_pixel(light->addressable_handle, x, has_white, color, light->val);
    }
}

// Ported from WLED's mode_running_lights (running_base, no saw, not dual): sine waves of color 1
// run along the strip over color 2, as WLED draws it with its Default palette. Intensity is
// WLED's "Wave width": the higher it is, the more waves fit on the strip.
static void effect_running(light_config_t *light, uint32_t now_ms) {
    uint16_t led_count = light_effects_buf_led_count(light);
    uint8_t *level = light->fx_state.buf;
    uint8_t x_scale = (uint8_t)(light_effects_wled_scale(light->effect_intensity) >> 2);
    uint16_t wled_speed = light_effects_wled_scale(light->effect_speed);
    uint32_t counter = light_effects_advance(&light->fx_state, now_ms, wled_speed) >> 9;

    for (uint16_t i = 0; i < led_count; i++) {
        level[i] = sin8((uint8_t)(i * x_scale - counter));
    }
    light_effects_render_blend(light);
}

// Single source of truth per effect: name (for the cmnd "effect" field) + render function,
// indexed by light_effect_t. Not static - light.c reads it to answer which effects exist.
const light_effect_entry_t light_effect_table[] = {
    [LIGHT_EFFECT_NONE] = {"solid", effect_solid},
    [LIGHT_EFFECT_BLINK] = {"blink", effect_blink},
    [LIGHT_EFFECT_BREATHE] = {"breathe", effect_breathe},
    [LIGHT_EFFECT_RAINBOW] = {"rainbow", effect_rainbow},
    [LIGHT_EFFECT_WASHING_MACHINE] = {"washing_machine", effect_washing_machine},
    [LIGHT_EFFECT_ANDROID] = {"android", effect_android},
    [LIGHT_EFFECT_FIRE_2012] = {"fire_2012", effect_fire_2012},
    [LIGHT_EFFECT_TWINKLE] = {"twinkle", effect_twinkle},
    [LIGHT_EFFECT_METEOR] = {"meteor", effect_meteor},
    [LIGHT_EFFECT_FLOW] = {"flow", effect_flow},
    [LIGHT_EFFECT_CANDLE_MULTI] = {"candle_multi", effect_candle_multi},
    [LIGHT_EFFECT_BLENDS] = {"blends", effect_blends},
    [LIGHT_EFFECT_FAIRYTWINKLE] = {"fairytwinkle", effect_fairytwinkle},
    [LIGHT_EFFECT_PALETTE] = {"palette", effect_palette},
    [LIGHT_EFFECT_RUNNING] = {"running", effect_running},
};

const size_t light_effect_table_size = sizeof(light_effect_table) / sizeof(light_effect_table[0]);

static void light_effects_render(light_config_t *light, uint32_t now_ms) {
    if (!light->addressable_handle) {
        return;
    }

    light_channel_t *ch = &light->channels[0]; // addressable lights have exactly one channel
    uint16_t led_count = ch->led_count;
    bool has_white = ch->has_white_channel;

    if (!light->on) {
        light_addressable_fill(light->addressable_handle, led_count, has_white, (light_color_t){0},
                               0);
        led_strip_refresh(light->addressable_handle);
        return;
    }

    light_effect_t effect = (light_effect_t)light->effect;
    if (effect >= light_effect_table_size || !light_effect_table[effect].fn) {
        effect = LIGHT_EFFECT_NONE;
    }
    light_effect_table[effect].fn(light, now_ms);

    led_strip_refresh(light->addressable_handle);
}
