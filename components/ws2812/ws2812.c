#include "ws2812.h"
#include "driver/rmt_tx.h"
#include <stdlib.h>
#include <app_utils.h>
#include <string.h>
#include "esp_attr.h"

#define RMT_RESOLUTION_HZ 10000000 // 10 MHz -> 1 tik = 100 ns

static size_t rmt_encode_led_strip(rmt_encoder_t *encoder, rmt_channel_handle_t channel,
                                   const void *primary_data, size_t data_size,
                                   rmt_encode_state_t *ret_state)
{
    rmt_led_strip_encoder_t *led_encoder = __containerof(encoder, rmt_led_strip_encoder_t, base);
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    rmt_encode_state_t state = RMT_ENCODING_RESET;
    size_t encoded_symbols = 0;

    switch (led_encoder->state) {
    // color
    case 0:
        encoded_symbols += led_encoder->bytes_encoder->encode(
            led_encoder->bytes_encoder, channel, primary_data, data_size, &session_state
        );
        if (session_state & RMT_ENCODING_COMPLETE) {
            led_encoder->state = 1; // set reset state
        }
        if (session_state & RMT_ENCODING_MEM_FULL) {
            state |= RMT_ENCODING_MEM_FULL;
            goto out;
        }
    // reset
    /* fall through */
    case 1:
        encoded_symbols += led_encoder->copy_encoder->encode(
            led_encoder->copy_encoder, channel, &led_encoder->reset_code, sizeof(led_encoder->reset_code), &session_state
        );
        if (session_state & RMT_ENCODING_COMPLETE) {
            led_encoder->state = 0;
            state |= RMT_ENCODING_COMPLETE;
        }
        if (session_state & RMT_ENCODING_MEM_FULL) {
            state |= RMT_ENCODING_MEM_FULL;
            goto out;
        }
    }
out:
    *ret_state = state;
    return encoded_symbols;
}

static esp_err_t rmt_del_led_strip_encoder(rmt_encoder_t *encoder)
{
    rmt_led_strip_encoder_t *led_encoder = __containerof(encoder, rmt_led_strip_encoder_t, base);
    rmt_del_encoder(led_encoder->bytes_encoder);
    rmt_del_encoder(led_encoder->copy_encoder);
    return ESP_OK;
}

static esp_err_t rmt_led_strip_encoder_reset(rmt_encoder_t *encoder)
{
    rmt_led_strip_encoder_t *led_encoder = __containerof(encoder, rmt_led_strip_encoder_t, base);
    rmt_encoder_reset(led_encoder->bytes_encoder);
    rmt_encoder_reset(led_encoder->copy_encoder);
    led_encoder->state = 0;
    return ESP_OK;
}

static bool IRAM_ATTR rmt_tx_done_cb(rmt_channel_handle_t tx_chan, const rmt_tx_done_event_data_t *edata, void *user_ctx)
{
    ws2812_strip_t *strip = (ws2812_strip_t *)user_ctx;
    atomic_store(&strip->tx_busy, false);
    return false;
}

esp_err_t ws2812_init(ws2812_strip_t *strip, gpio_num_t gpio_num, bool use_dma)
{
    if (!strip) return ESP_ERR_INVALID_ARG;
    memset(strip, 0, sizeof(ws2812_strip_t));

    rmt_tx_channel_config_t tx_chan_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = gpio_num,
        .mem_block_symbols = use_dma ? 512 : 48,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .trans_queue_depth = 1,
        .flags.with_dma = use_dma,
    };
    CHECK_ERR(rmt_new_tx_channel(&tx_chan_config, &strip->channel));

    strip->encoder.base.encode = rmt_encode_led_strip;
    strip->encoder.base.del = rmt_del_led_strip_encoder;
    strip->encoder.base.reset = rmt_led_strip_encoder_reset;

    rmt_bytes_encoder_config_t bytes_encoder_config = {
        .bit0 = { .level0 = 1, .duration0 = 4, .level1 = 0, .duration1 = 8 }, // 400 ns H, 800 ns L
        .bit1 = { .level0 = 1, .duration0 = 8, .level1 = 0, .duration1 = 4 }, // 800 ns H, 400 ns L
        .flags.msb_first = 1,
    };
    CHECK_ERR(rmt_new_bytes_encoder(&bytes_encoder_config, &strip->encoder.bytes_encoder));

    rmt_copy_encoder_config_t copy_encoder_config = {};
    CHECK_ERR(rmt_new_copy_encoder(&copy_encoder_config, &strip->encoder.copy_encoder));

    strip->encoder.reset_code = (rmt_symbol_word_t){
        .level0 = 0, .duration0 = 250,
        .level1 = 0, .duration1 = 250,
    };

    atomic_init(&strip->tx_busy, false);

    rmt_tx_event_callbacks_t cbs = {
        .on_trans_done = rmt_tx_done_cb,
    };
    CHECK_ERR(rmt_tx_register_event_callbacks(strip->channel, &cbs, strip));

    return rmt_enable(strip->channel);
}

esp_err_t ws2812_send_async(ws2812_strip_t *strip, const uint8_t *pixel_data, size_t data_size)
{
    if (!strip || !pixel_data) {
        return ESP_ERR_INVALID_ARG;
    }
    if (atomic_load(&strip->tx_busy)) {
        return ESP_ERR_INVALID_STATE;
    }

    rmt_transmit_config_t tx_config = {
        .loop_count = 0,
    };

    atomic_store(&strip->tx_busy, true);
    esp_err_t err = rmt_transmit(strip->channel, &strip->encoder.base, pixel_data, data_size, &tx_config);
    if (err != ESP_OK) {
        atomic_store(&strip->tx_busy, false);
    }
    return err;
}

bool ws2812_is_busy(ws2812_strip_t *strip)
{
    return atomic_load(&strip->tx_busy);
}