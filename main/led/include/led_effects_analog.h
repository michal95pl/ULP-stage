#pragma once

#include <stdint.h>
#include "led_color.h"

typedef struct {
    float audio_smooth;
} led_analog_state_t;

void led_effects_analog_render(uint8_t out_rgb[3], const led_effect_cfg_t *cfg, led_analog_state_t *state, const float *audio_bands, uint16_t band_count, float vu_level, float phase);

void led_effects_analog_render_startup(uint8_t out_rgb[3], led_rgb_t color, uint8_t brightness, float progress);