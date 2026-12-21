#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "led_types.h"

#define STAGE_DIGITAL_LED_COUNT 2
#define STAGE_ANALOG_LED_COUNT  2

typedef struct {
    bool synch;
    uint8_t eq_gain;
    uint8_t eq_peak_decay;
    uint8_t vu_gain;
    uint8_t vu_peak_decay;
    led_effect_cfg_t addressable_strips[STAGE_DIGITAL_LED_COUNT];
    led_effect_cfg_t analog_strips[STAGE_ANALOG_LED_COUNT];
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