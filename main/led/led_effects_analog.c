#include "led_effects_analog.h"
#include "led_color.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>

#define ANALOG_EQ_SMOOTH_ALPHA 0.32f
#define ANALOG_VU_SMOOTH_ALPHA 0.40f
#define STARTUP_FILL_RATIO 0.70f

static inline void write_rgb(uint8_t out_rgb[3], led_rgb_t c, uint8_t brightness)
{
    out_rgb[0] = led_scale_brightness(c.r, brightness);
    out_rgb[1] = led_scale_brightness(c.g, brightness);
    out_rgb[2] = led_scale_brightness(c.b, brightness);
}

static void render_solid(uint8_t out_rgb[3], const led_effect_cfg_t *cfg)
{
    write_rgb(out_rgb, cfg->color1, cfg->brightness);
}

void led_effects_analog_render_startup(uint8_t out_rgb[3], led_rgb_t color, uint8_t brightness, float progress)
{
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    float ratio = (progress < STARTUP_FILL_RATIO)
        ? (progress / STARTUP_FILL_RATIO)
        : (1.0f - (progress - STARTUP_FILL_RATIO) / (1.0f - STARTUP_FILL_RATIO));

    uint8_t cur_brightness = (uint8_t)((float)brightness * ratio + 0.5f);
    write_rgb(out_rgb, color, cur_brightness);
}

static void render_rainbow(uint8_t out_rgb[3], const led_effect_cfg_t *cfg, float phase)
{
    led_hsv_t hsv1 = led_rgb_to_hsv(cfg->color1);
    led_hsv_t hsv2 = led_rgb_to_hsv(cfg->color2);

    bool full_spectrum = (fabsf(hsv2.h - hsv1.h) < 1.0f) || (hsv1.s < 0.05f && hsv2.s < 0.05f);
    led_hsv_t cur;

    if (full_spectrum) {
        cur.h = fmodf(hsv1.h + phase * 360.0f, 360.0f);
        cur.s = 1.0f;
        cur.v = 1.0f;
    } else {
        float t = led_ping_pong(phase);
        cur.h = hsv1.h + (hsv2.h - hsv1.h) * t;
        cur.s = hsv1.s + (hsv2.s - hsv1.s) * t;
        cur.v = hsv1.v + (hsv2.v - hsv1.v) * t;
    }

    write_rgb(out_rgb, led_hsv_to_rgb(cur), cfg->brightness);
}

static void render_audio_eq(uint8_t out_rgb[3], const led_effect_cfg_t *cfg, led_analog_state_t *state, const float *bands, uint16_t band_count)
{
    led_hsv_t base_hsv = led_rgb_to_hsv(cfg->color1);
    led_hsv_t bass_hsv = led_rgb_to_hsv(cfg->color2);

    float analog_level = 0.0f;
    if (bands && band_count > 0) {
        float max_v = bands[0];
        float sum_v = 0.0f;
        for (uint16_t i = 0; i < band_count; i++) {
            if (bands[i] > max_v) {
                max_v = bands[i];
            }
            sum_v += bands[i];
        }
        float mean_v = sum_v / (float)band_count;
        analog_level = 0.6f * max_v + 0.4f * mean_v;
    }

    state->audio_smooth += (analog_level - state->audio_smooth) * ANALOG_EQ_SMOOTH_ALPHA;
    float vol = state->audio_smooth;

    if (vol < 0.0f) vol = 0.0f;
    if (vol > 1.0f) vol = 1.0f;

    float t = powf(vol, 2.2f);
    led_hsv_t mixed = mix_hsv(base_hsv, bass_hsv, t);
    write_rgb(out_rgb, led_hsv_to_rgb(mixed), cfg->brightness);
}

static void render_audio_vu(uint8_t out_rgb[3], const led_effect_cfg_t *cfg, led_analog_state_t *state, float vu_level)
{
    if (vu_level < 0.0f) vu_level = 0.0f;
    if (vu_level > 1.0f) vu_level = 1.0f;

    led_hsv_t bg_hsv = led_rgb_to_hsv(cfg->color1);
    led_hsv_t fg_hsv = led_rgb_to_hsv(cfg->color2);

    if (state != NULL) {
        state->audio_smooth += (vu_level - state->audio_smooth) * ANALOG_VU_SMOOTH_ALPHA;
        vu_level = state->audio_smooth;
    }

    if (vu_level < 0.0f) vu_level = 0.0f;
    if (vu_level > 1.0f) vu_level = 1.0f;

    float t = powf(vu_level, 1.8f);
    led_hsv_t mixed = mix_hsv(bg_hsv, fg_hsv, t);
    write_rgb(out_rgb, led_hsv_to_rgb(mixed), cfg->brightness);
}

void led_effects_analog_render(uint8_t out_rgb[3], const led_effect_cfg_t *cfg, led_analog_state_t *state, const float *audio_bands, uint16_t band_count, float vu_level, float phase)
{
    switch ((led_analog_effect_t)cfg->effect) {
    case LED_ANALOG_EFFECT_SOLID:
        render_solid(out_rgb, cfg);
        break;

    case LED_ANALOG_EFFECT_RAINBOW:
        render_rainbow(out_rgb, cfg, phase);
        break;

    case LED_ANALOG_EFFECT_AUDIO_EQ:
        render_audio_eq(out_rgb, cfg, state, audio_bands, band_count);
        break;

    case LED_ANALOG_EFFECT_AUDIO_VU:
        render_audio_vu(out_rgb, cfg, state, vu_level);
    break;

    default:
        memset(out_rgb, 0, 3);
        break;
    }
}