#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_err.h"

typedef struct {
    rmt_encoder_t base;
    rmt_encoder_t *bytes_encoder;
    rmt_encoder_t *copy_encoder;
    int state;
    rmt_symbol_word_t reset_code;
} rmt_led_strip_encoder_t;

typedef enum {
    WS2812_BACKEND_RMT = 0,
    WS2812_BACKEND_SPI,
} ws2812_backend_t;

typedef struct {
    ws2812_backend_t backend;
    atomic_bool tx_busy;
    union {
        struct {
            rmt_channel_handle_t channel;
            rmt_led_strip_encoder_t encoder;
        } rmt;
        struct {
            spi_device_handle_t dev;
            spi_transaction_t trans;
            uint8_t *dma_buf;
            size_t max_led_count;
            bool trans_queued;
        } spi;
    };
} ws2812_strip_t;

esp_err_t ws2812_init_rmt(ws2812_strip_t *strip, gpio_num_t gpio_num, size_t mem_block_symbols, bool use_dma);
esp_err_t ws2812_init_spi(ws2812_strip_t *strip, spi_host_device_t host, gpio_num_t gpio_num, size_t max_led_count);

bool ws2812_is_busy(ws2812_strip_t *strip);
esp_err_t ws2812_send_async(ws2812_strip_t *strip, const uint8_t *pixel_data, size_t data_size);