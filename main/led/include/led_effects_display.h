#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "mobile_state.h"

#define LED_DISPLAY_WIDTH 32U
#define LED_DISPLAY_HEIGHT 8U

typedef struct {
    float text_offset_x;
    float eq_smooth[LED_DISPLAY_WIDTH];
} led_display_state_t;

void led_effects_display_render(uint8_t *out_grb_buf, const mobile_display_data_t *cfg, led_display_state_t *state, const uint8_t *frames_buf, size_t frames_len, const float *audio_bands, uint16_t band_count, uint32_t dt_ms);

void led_effects_display_render_startup(uint8_t *out_grb_buf, uint8_t brightness, float progress);