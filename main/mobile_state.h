#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "led_types.h"

#define MOBILE_DISPLAY_TEXT_MAX_LEN 32
#define MOBILE_DISPLAY_MAX_FRAME_BYTES (3 + 8 * 8 * 3 * 4) // width + height + maxPages + 8x8 rgb * pages

typedef enum {
    MOBILE_DISPLAY_EFFECT_MATRIX = 0,
    MOBILE_DISPLAY_EFFECT_TEXT,
    MOBILE_DISPLAY_EFFECT_AUDIO_EQ,
} mobile_display_effect_t;

typedef enum {
    MOBILE_BIND_NONE = -1,
    MOBILE_BINDS_FLASH,
    MOBILE_BINDS_EQ,
    MOBILE_BINDS_RAINBOW
} mobile_binds_t;

typedef struct {
    char display_text[MOBILE_DISPLAY_TEXT_MAX_LEN];
    led_rgb_t text_color;
    led_rgb_t eq_color;
    uint8_t display_brightness;
    uint8_t text_speed;
    mobile_display_effect_t display_effect;
} mobile_display_data_t;

typedef struct {
    bool synch;
    bool binds_enabled;
    mobile_binds_t binds[3];
    led_rgb_t bind_colors[3];
    mobile_display_data_t display_data;
    led_effect_cfg_t strip_data;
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


esp_err_t mobile_state_set_display_frames(const uint8_t *data, size_t len);
size_t mobile_state_get_display_frames(uint8_t *out_buf, size_t max_len);