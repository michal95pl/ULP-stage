#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define STAGE_DIGITAL_LED_COUNT 2
#define STAGE_ANALOG_LED_COUNT  2

typedef enum {
    DIGITAL_EFFECT_SOLID = 0,
    DIGITAL_EFFECT_RAINBOW,
    DIGITAL_EFFECT_GRADIENT,
    DIGITAL_EFFECT_AUDIO_EQ,
    DIGITAL_EFFECT_AUDIO_VU,
} digital_effect_t;

typedef enum {
    ANALOG_EFFECT_SOLID = 0,
    ANALOG_EFFECT_RAINBOW,
    ANALOG_EFFECT_AUDIO_PULSE,
} analog_effect_t;

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} stage_rgb_t;

typedef struct {
    uint8_t brightness;
    uint8_t effect;
    uint8_t sensitivity;
    uint8_t threshold;
    uint8_t smoothness;
    uint8_t speed_effect;
    stage_rgb_t color1;
    stage_rgb_t color2;
} stage_led_strip_t;

typedef struct {
    bool synch;
    stage_led_strip_t addressable_strips[STAGE_DIGITAL_LED_COUNT];
    stage_led_strip_t analog_strips[STAGE_ANALOG_LED_COUNT];
} stage_state_t;

/**
 * @brief Retrieves a pointer to the global device state instance.
 *
 * @return Pointer to the internal static @ref stage_state_t structure.
 */
stage_state_t *stage_state_get(void);

/**
 * @brief Serializes the current device state into JSON string.
 *
 * @param[out] out_buf  Destination buffer for the JSON string.
 * @param[in]  buf_size Size of @p out_buf in bytes.
 *
 * @return Length of the generated JSON string (excluding null terminator) on success,
 *         or `-1` if arguments are invalid, memory allocation fails, or @p out_buf is too small.
 */
size_t stage_state_encode_json(char *out_buf, size_t buf_size);