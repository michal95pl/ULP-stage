#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define MOBILE_DISPLAY_TEXT_MAX_LEN 32

typedef enum {
    MOBILE_DISPLAY_EFFECT_MATRIX = 0,
    MOBILE_DISPLAY_EFFECT_TEXT,
    MOBILE_STRIP_EFFECT_AUDIO_EQ,
} mobile_display_effect_t;

typedef enum {
    MOBILE_STRIP_EFFECT_COLOR = 0,
    MOBILE_STRIP_EFFECT_RAINBOW,
    MOBILE_STRIP_EFFECT_GRADIENT,
    MOBILE_STRIP_EFFECT_AUDIO_VU,
} mobile_strip_effect_t;

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} mobile_rgb_t;

typedef struct {
    char display_text[MOBILE_DISPLAY_TEXT_MAX_LEN];
    mobile_rgb_t text_color;
    uint8_t display_brightness;
    mobile_display_effect_t display_effect;
} mobile_display_data_t;

typedef struct {
    uint8_t brightness;
    uint8_t speed_effect;
    mobile_strip_effect_t effect;
    mobile_rgb_t first_color;
    mobile_rgb_t second_color;
} mobile_strip_data_t;

typedef struct {
    bool synch;
    mobile_display_data_t display_data;
    mobile_strip_data_t strip_data;
} mobile_state_t;

/**
 * @brief Retrieves a pointer to the global mobile device state instance.
 *
 * @return Pointer to the internal static @ref mobile_state_t structure.
 */
mobile_state_t *mobile_state_get(void);

/**
 * @brief Serializes the current mobile device state into a JSON string.
 *
 * @param[out] out_buf  Destination buffer for the JSON string.
 * @param[in]  buf_size Size of @p out_buf in bytes.
 *
 * @return Length of the generated JSON string (excluding null terminator) on success,
 *         or `-1` if arguments are invalid, memory allocation fails, or @p out_buf is too small.
 */
size_t mobile_state_encode_json(char *out_buf, size_t buf_size);