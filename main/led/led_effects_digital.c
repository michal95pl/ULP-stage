#include "led_effects_digital.h"
#include "led_color.h"
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define STARTUP_PULSE_LEN   3
#define STARTUP_FILL_RATIO  0.70f

static inline void write_pixel_grb(uint8_t *buf, uint16_t idx, led_rgb_t c, uint8_t brightness)
{
    size_t offset = (size_t)idx * 3;
    buf[offset + 0] = led_scale_brightness(c.g, brightness);
    buf[offset + 1] = led_scale_brightness(c.r, brightness);
    buf[offset + 2] = led_scale_brightness(c.b, brightness);
}

static void render_solid(uint8_t *buf, uint16_t count, const led_effect_cfg_t *cfg)
{
    for (uint16_t i = 0; i < count; i++) {
        write_pixel_grb(buf, i, cfg->color1, cfg->brightness);
    }
}

static void render_gradient(uint8_t *buf, uint16_t count, const led_effect_cfg_t *cfg, float phase)
{
    for (uint16_t i = 0; i < count; i++) {
        float pos = (count > 1) ? ((float)i / (float)(count - 1)) : 0.0f;
        float t = (cfg->speed_effect == 0) ? pos : led_ping_pong(pos * 0.5f + phase);
        led_rgb_t c = led_lerp_rgb(cfg->color1, cfg->color2, t);
        write_pixel_grb(buf, i, c, cfg->brightness);
    }
}

static float interp_band(const float *bands, uint16_t band_count, float pos)
{
    float idx_f = pos * (float)(band_count - 1);
    uint16_t i0 = (uint16_t)idx_f;
    uint16_t i1 = (i0 + 1 < band_count) ? (i0 + 1) : i0;
    float frac  = idx_f - (float)i0;

    return bands[i0] + (bands[i1] - bands[i0]) * frac;
}

static void render_audio_eq(uint8_t *buf, uint16_t led_count, const led_effect_cfg_t *cfg, const float *bands, uint16_t band_count)
{
    led_hsv_t base_hsv = led_rgb_to_hsv(cfg->color1);
    led_hsv_t bass_hsv = led_rgb_to_hsv(cfg->color2);

    for (uint16_t i = 0; i < led_count; i++) {
        float pos = (led_count > 1) ? ((float)i / (float)(led_count - 1)) : 0.0f;
        float vol = interp_band(bands, band_count, pos);

        if (vol < 0.0f) vol = 0.0f;
        if (vol > 1.0f) vol = 1.0f;

        float t = powf(vol, 2.2f);

        led_hsv_t mixed = mix_hsv(base_hsv, bass_hsv, t);
        write_pixel_grb(buf, i, led_hsv_to_rgb(mixed), cfg->brightness);
    }
}

static void render_rainbow(uint8_t *buf, uint16_t count, const led_effect_cfg_t *cfg, float phase)
{
    led_hsv_t hsv1 = led_rgb_to_hsv(cfg->color1);
    led_hsv_t hsv2 = led_rgb_to_hsv(cfg->color2);

    bool full_spectrum = (fabsf(hsv2.h - hsv1.h) < 1.0f) || (hsv1.s < 0.05f && hsv2.s < 0.05f);

    for (uint16_t i = 0; i < count; i++) {
        float pos = (float)i / (float)count;
        led_hsv_t cur;

        if (full_spectrum) {
            cur.h = fmodf(hsv1.h + (pos + phase) * 360.0f, 360.0f);
            cur.s = 1.0f;
            cur.v = 1.0f;
        } else {
            float t = led_ping_pong(pos + phase);
            cur.h = hsv1.h + (hsv2.h - hsv1.h) * t;
            cur.s = hsv1.s + (hsv2.s - hsv1.s) * t;
            cur.v = hsv1.v + (hsv2.v - hsv1.v) * t;
        }

        write_pixel_grb(buf, i, led_hsv_to_rgb(cur), cfg->brightness);
    }
}

static void render_audio_vu(uint8_t *buf, uint16_t led_count, const led_effect_cfg_t *cfg, float vu_level)
{
    if (vu_level < 0.0f) vu_level = 0.0f;
    if (vu_level > 1.0f) vu_level = 1.0f;

    led_hsv_t bg_hsv = led_rgb_to_hsv(cfg->color1); // brak dźwięku (tło)
    led_hsv_t fg_hsv = led_rgb_to_hsv(cfg->color2); // aktywny dźwięk (VU)

    float lit_f = vu_level * (float)led_count;

    for (uint16_t i = 0; i < led_count; i++) {
        float t = lit_f - (float)i;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;

        led_hsv_t cur = mix_hsv(bg_hsv, fg_hsv, t);
        write_pixel_grb(buf, i, led_hsv_to_rgb(cur), cfg->brightness);
    }
}

void led_effects_digital_render(uint8_t *out_grb_buf, uint16_t led_count, const led_effect_cfg_t *cfg, const float *audio_bands, uint16_t band_count, float vu_level, float phase)
{
    if (!out_grb_buf || !cfg || led_count == 0) {
        return;
    }

    switch ((led_digital_effect_t)cfg->effect) {
    case LED_EFFECT_SOLID:
        render_solid(out_grb_buf, led_count, cfg);
        break;

    case LED_EFFECT_GRADIENT:
        render_gradient(out_grb_buf, led_count, cfg, phase);
        break;

    case LED_EFFECT_RAINBOW:
        render_rainbow(out_grb_buf, led_count, cfg, phase);
        break;
    
    case LED_EFFECT_AUDIO_EQ:
        render_audio_eq(out_grb_buf, led_count, cfg, audio_bands, band_count);
    break;

    case LED_EFFECT_AUDIO_VU:
        render_audio_vu(out_grb_buf, led_count, cfg, vu_level);
    break;

    default:
        memset(out_grb_buf, 0, (size_t)led_count * 3);
        break;
    }
}

void led_effects_digital_render_startup(uint8_t *out_grb_buf, uint16_t led_count, led_rgb_t color, uint8_t brightness, float progress)
{
    if (!out_grb_buf || led_count == 0) {
        return;
    }

    memset(out_grb_buf, 0, (size_t)led_count * 3);

    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    if (progress >= STARTUP_FILL_RATIO) {
        float fade_t = (progress - STARTUP_FILL_RATIO) / (1.0f - STARTUP_FILL_RATIO);
        uint8_t cur_brightness = (uint8_t)((float)brightness * (1.0f - fade_t) + 0.5f);

        for (uint16_t i = 0; i < led_count; i++) {
            write_pixel_grb(out_grb_buf, i, color, cur_brightness);
        }
        return;
    }

    float move_progress = progress / STARTUP_FILL_RATIO;
    int total_travel = (int)led_count + STARTUP_PULSE_LEN;
    int left_head = (int)(move_progress * (float)total_travel);
    int right_head = ((int)led_count - 1) - left_head;
    int half = (int)led_count / 2;

    for (int k = 0; k < STARTUP_PULSE_LEN; k++) {
        int idx = left_head - k;
        if (idx >= 0 && idx < (int)led_count) {
            write_pixel_grb(out_grb_buf, (uint16_t)idx, color, brightness);
        }
    }

    for (int k = 0; k < STARTUP_PULSE_LEN; k++) {
        int idx = right_head + k;
        if (idx >= 0 && idx < (int)led_count) {
            write_pixel_grb(out_grb_buf, (uint16_t)idx, color, brightness);
        }
    }

    if (left_head >= half) {
        int fill_end = (left_head < (int)led_count) ? left_head : ((int)led_count - 1);
        for (int i = half; i <= fill_end; i++) {
            write_pixel_grb(out_grb_buf, (uint16_t)i, color, brightness);
        }
    }

    if (right_head < half) {
        int fill_start = (right_head >= 0) ? right_head : 0;
        for (int i = fill_start; i < half; i++) {
            write_pixel_grb(out_grb_buf, (uint16_t)i, color, brightness);
        }
    }
}

void led_effects_digital_render_custom(uint8_t *out_grb_buf, uint16_t led_count, const led_rgb_t *colors, uint8_t brightness)
{
    if (!out_grb_buf || !colors || led_count == 0) {
        return;
    }

    for (uint16_t i = 0; i < led_count; i++) {
        write_pixel_grb(out_grb_buf, i, colors[i], brightness);
    }
}