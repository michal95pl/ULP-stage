#include "led_color.h"
#include <math.h>

uint8_t led_scale_brightness(uint8_t val, uint8_t brightness)
{
    return (uint8_t)(((uint32_t)val * brightness) / 100);
}

led_rgb_t led_lerp_rgb(led_rgb_t c1, led_rgb_t c2, float t)
{
    led_rgb_t out = {
        .r = (uint8_t)(c1.r + (c2.r - c1.r) * t + 0.5f),
        .g = (uint8_t)(c1.g + (c2.g - c1.g) * t + 0.5f),
        .b = (uint8_t)(c1.b + (c2.b - c1.b) * t + 0.5f),
    };
    return out;
}

float led_ping_pong(float phase)
{
    float p = fmodf(phase, 1.0f);
    return (p < 0.5f) ? (p * 2.0f) : ((1.0f - p) * 2.0f);
}

float led_step_phase(float current_phase, uint32_t dt_ms, uint8_t speed_effect)
{
    if (speed_effect == 0) {
        return current_phase;
    }
    // 100 -> 1 cycle\s, 10 -> 0.10 cycle\s
    float cycles_per_sec = (float)speed_effect * 0.01f;
    float next_phase = current_phase + (dt_ms * 0.001f) * cycles_per_sec;
    return fmodf(next_phase, 1.0f);
}

led_hsv_t led_rgb_to_hsv(led_rgb_t rgb)
{
    float r = rgb.r / 255.0f;
    float g = rgb.g / 255.0f;
    float b = rgb.b / 255.0f;

    float max_c = fmaxf(r, fmaxf(g, b));
    float min_c = fminf(r, fminf(g, b));
    float delta = max_c - min_c;

    led_hsv_t hsv = { .h = 0.0f, .s = 0.0f, .v = max_c };

    if (delta > 1e-5f) {
        hsv.s = (max_c > 0.0f) ? (delta / max_c) : 0.0f;
        if (max_c == r) {
            hsv.h = 60.0f * fmodf(((g - b) / delta), 6.0f);
        } else if (max_c == g) {
            hsv.h = 60.0f * (((b - r) / delta) + 2.0f);
        } else {
            hsv.h = 60.0f * (((r - g) / delta) + 4.0f);
        }
        if (hsv.h < 0.0f) {
            hsv.h += 360.0f;
        }
    }
    return hsv;
}

led_rgb_t led_hsv_to_rgb(led_hsv_t hsv)
{
    float h = fmodf(hsv.h, 360.0f);
    if (h < 0.0f) {
        h += 360.0f;
    }

    float c = hsv.v * hsv.s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = hsv.v - c;

    float r = 0.0f, g = 0.0f, b = 0.0f;
    if (h < 60.0f)       { r = c; g = x; b = 0; }
    else if (h < 120.0f) { r = x; g = c; b = 0; }
    else if (h < 180.0f) { r = 0; g = c; b = x; }
    else if (h < 240.0f) { r = 0; g = x; b = c; }
    else if (h < 300.0f) { r = x; g = 0; b = c; }
    else                 { r = c; g = 0; b = x; }

    led_rgb_t out = {
        .r = (uint8_t)((r + m) * 255.0f + 0.5f),
        .g = (uint8_t)((g + m) * 255.0f + 0.5f),
        .b = (uint8_t)((b + m) * 255.0f + 0.5f),
    };
    return out;
}

led_hsv_t mix_hsv(led_hsv_t c1, led_hsv_t c2, float t)
{
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    float h1 = c1.h, h2 = c2.h;
    float s1 = c1.s, s2 = c2.s;

    if (c1.v < 0.05f) {
        h1 = h2;
        s1 = s2;
    } else if (c2.v < 0.05f) {
        h2 = h1;
        s2 = s1;
    } else if (c1.s < 0.05f) {
        h1 = h2;
    } else if (c2.s < 0.05f) {
        h2 = h1;
    }

    float dh = fmodf(h2 - h1 + 540.0f, 360.0f) - 180.0f;
    float h  = fmodf(h1 + dh * t + 360.0f, 360.0f);

    led_hsv_t out = {
        .h = h,
        .s = s1 + (s2 - s1) * t,
        .v = c1.v + (c2.v - c1.v) * t,
    };
    return out;
}