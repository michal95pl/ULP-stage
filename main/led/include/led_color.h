#pragma once

#include <stdint.h>
#include "stage_state.h"
#include "led_types.h"

/**
 * @brief Scales a single 8-bit color channel by a percentage brightness value.
 *
 * @param val Input color channel intensity
 * @param brightness Brightness percentage (0-100).
 * @return Scaled channel intensity.
 */
uint8_t led_scale_brightness(uint8_t val, uint8_t brightness);

/**
 * @brief Linearly interpolates between two RGB colors.
 *
 * @param c1 Start RGB color
 * @param c2 End RGB color
 * @param t  Interpolation factor [0-1].
 * @return Interpolated RGB color rounded to the nearest integer per channel.
 */
led_rgb_t led_lerp_rgb(led_rgb_t c1, led_rgb_t c2, float t);

/**
 * @brief Converts RGB to the HSV
 *
 * @param rgb Input RGB color.
 * @return Equivalent color in HSV representation (H: 0-360, S: 0-1, V: 0-1).
 */
led_hsv_t led_rgb_to_hsv(led_rgb_t rgb);

/**
 * @brief Converts HSV to RGB
 *
 * @param[in] hsv Input HSV color (H wraps automatically around 360.0f).
 * @return Equivalent RGB color
 */
led_rgb_t led_hsv_to_rgb(led_hsv_t hsv);

/**
 * @brief Advances the normalized animation phase based on elapsed time and speed.
 *
 * @param current_phase Current animation phase (0-1)
 * @param dt_ms Elapsed time since the last frame in milliseconds.
 * @param speed_effect  Effect speed setting (0 = paused, 100 = 1.0 cycle/sec).
 * @return Updated animation phase (0-1)
 */
float led_step_phase(float current_phase, uint32_t dt_ms, uint8_t speed_effect);

/**
 * @brief Maps a cyclic phase (0-1) to a triangular ping-pong wave.
 *
 * Ramps linearly from 0.0f to 1.0f during the first half of the cycle [0.0f .. 0.5f),
 * and back down from 1.0f to 0.0f during the second half [0.5f .. 1.0f).
 *
 * @param phase Input cyclic phase
 * @return Triangular wave (0-1)
 */
float led_ping_pong(float phase);

led_hsv_t mix_hsv(led_hsv_t c1, led_hsv_t c2, float t);