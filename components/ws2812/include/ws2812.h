#pragma once

#include <stdint.h>
#include "driver/rmt_tx.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include <stdatomic.h>

typedef struct {
    rmt_encoder_t base;
    rmt_encoder_t *bytes_encoder;
    rmt_encoder_t *copy_encoder;
    int state;
    rmt_symbol_word_t reset_code;
} rmt_led_strip_encoder_t;

typedef struct {
    rmt_channel_handle_t channel;
    rmt_led_strip_encoder_t encoder;
    atomic_bool tx_busy;
} ws2812_strip_t;


/**
 * @brief Initializes the WS2812B LED strip driver using the RMT peripheral.
 *
 * @param[out] strip    Pointer to the WS2812B strip handle structure.
 * @param[in]  gpio_num GPIO pin number connected to the LED strip data line (DIN).
 */
esp_err_t ws2812_init(ws2812_strip_t *strip, gpio_num_t gpio_num, bool use_dma);

/**
 * @brief Checks whether an asynchronous RMT transmission is currently in progress.
 *
 * @param[in] strip Pointer to the WS2812B strip handle structure.
 * @return
 *      - true if the RMT channel is currently transmitting data
 *      - false if the channel is idle and ready for a new frame
 */
bool ws2812_is_busy(ws2812_strip_t *strip);

/**
 * @brief Starts an asynchronous (non-blocking) pixel data transmission to the LED strip.
 *
 * @param[in,out] strip      Pointer to the WS2812B strip handle structure.
 * @param[in]     pixel_data Pointer to the color buffer in GRB byte order (3 bytes per LED).
 * @param[in]     data_size  Size of the @p pixel_data buffer in bytes.
 * @return
 *      - ESP_OK if transmission was started successfully
 *      - ESP_ERR_INVALID_ARG if @p strip or @p pixel_data is NULL
 *      - ESP_ERR_INVALID_STATE if a previous transmission is still in progress
 *      - Other esp_err_t codes from rmt_transmit()
 */
esp_err_t ws2812_send_async(ws2812_strip_t *strip, const uint8_t *pixel_data, size_t data_size);