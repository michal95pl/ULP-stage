#pragma once

#include <stdint.h>

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} led_rgb_t;

typedef struct {
    float h; // 0-360
    float s; // 0-1
    float v; // 0-1
} led_hsv_t;

typedef enum {
    LED_EFFECT_SOLID = 0,
    LED_EFFECT_RAINBOW,
    LED_EFFECT_GRADIENT,
    LED_EFFECT_AUDIO_EQ,
    LED_EFFECT_AUDIO_VU,
} led_digital_effect_t;

typedef enum {
    LED_ANALOG_EFFECT_SOLID = 0,
    LED_ANALOG_EFFECT_RAINBOW,
    LED_ANALOG_EFFECT_AUDIO_EQ,
    LED_ANALOG_EFFECT_AUDIO_VU,
} led_analog_effect_t;

typedef struct {
    uint8_t   brightness;
    uint8_t   speed_effect;
    uint8_t   effect;
    led_rgb_t color1;
    led_rgb_t color2;
} led_effect_cfg_t;