#pragma once

#include <stdint.h>
#include "led_types.h"

/**
 * @brief Renders a single animation frame for a digital LED strip into a GRB buffer.
 *
 *
 * @param[out] out_grb_buf pixel buffer
 * @param[in]  led_count   Number of LEDs
 * @param[in]  cfg         strip configuration
 * @param[in]  phase       Animation phase (0-1)
 */
void led_effects_digital_render(uint8_t *out_grb_buf, uint16_t led_count, const led_effect_cfg_t *cfg, const float *audio_bands, uint16_t band_count, float vu_level, float phase);

void led_effects_digital_render_startup(uint8_t *out_grb_buf, uint16_t led_count, led_rgb_t color, uint8_t brightness, float progress);

void led_effects_digital_render_custom(uint8_t *out_grb_buf, uint16_t led_count, const led_rgb_t *colors, uint8_t brightness);