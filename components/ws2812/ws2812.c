#include "ws2812.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include <app_utils.h>
#include <stdlib.h>
#include <string.h>

#define RMT_RESOLUTION_HZ       10000000 // 10 MHz -> 1 tick = 100 ns
#define WS2812_SPI_CLOCK_HZ     2500000  // 2.5 MHz -> 1 bit = 400 ns (3 SPI bits = 1 bit WS2812)
#define WS2812_SPI_RESET_BYTES  32       // 32 * 8 * 400 ns = ~102 us

static size_t IRAM_ATTR rmt_encode_led_strip(rmt_encoder_t *encoder, rmt_channel_handle_t channel, const void *primary_data, size_t data_size, rmt_encode_state_t *ret_state)
{
    rmt_led_strip_encoder_t *led_encoder = __containerof(encoder, rmt_led_strip_encoder_t, base);
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    rmt_encode_state_t state = RMT_ENCODING_RESET;
    size_t encoded_symbols = 0;

    switch (led_encoder->state) {
    case 0:
        encoded_symbols += led_encoder->bytes_encoder->encode(led_encoder->bytes_encoder, channel, primary_data, data_size, &session_state);
        if (session_state & RMT_ENCODING_COMPLETE) {
            led_encoder->state = 1;
        }
        if (session_state & RMT_ENCODING_MEM_FULL) {
            state |= RMT_ENCODING_MEM_FULL;
            goto out;
        }

    case 1:
        encoded_symbols += led_encoder->copy_encoder->encode(led_encoder->copy_encoder, channel, &led_encoder->reset_code, sizeof(led_encoder->reset_code), &session_state);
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

esp_err_t ws2812_init_rmt(ws2812_strip_t *strip, gpio_num_t gpio_num, size_t mem_block_symbols, bool use_dma)
{
    if (!strip) return ESP_ERR_INVALID_ARG;
    memset(strip, 0, sizeof(ws2812_strip_t));
    strip->backend = WS2812_BACKEND_RMT;

    rmt_tx_channel_config_t tx_chan_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = gpio_num,
        .mem_block_symbols = mem_block_symbols,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .trans_queue_depth = 1,
        .flags.with_dma = use_dma,
    };
    CHECK_ERR(rmt_new_tx_channel(&tx_chan_config, &strip->rmt.channel));

    strip->rmt.encoder.base.encode = rmt_encode_led_strip;
    strip->rmt.encoder.base.del = rmt_del_led_strip_encoder;
    strip->rmt.encoder.base.reset = rmt_led_strip_encoder_reset;

    rmt_bytes_encoder_config_t bytes_encoder_config = {
        .bit0 = { .level0 = 1, .duration0 = 4, .level1 = 0, .duration1 = 8 },
        .bit1 = { .level0 = 1, .duration0 = 8, .level1 = 0, .duration1 = 4 },
        .flags.msb_first = 1,
    };
    CHECK_ERR(rmt_new_bytes_encoder(&bytes_encoder_config, &strip->rmt.encoder.bytes_encoder));

    rmt_copy_encoder_config_t copy_encoder_config = {};
    CHECK_ERR(rmt_new_copy_encoder(&copy_encoder_config, &strip->rmt.encoder.copy_encoder));

    strip->rmt.encoder.reset_code = (rmt_symbol_word_t){
        .level0 = 0, .duration0 = 250,
        .level1 = 0, .duration1 = 250,
    };

    atomic_init(&strip->tx_busy, false);

    rmt_tx_event_callbacks_t cbs = {
        .on_trans_done = rmt_tx_done_cb,
    };
    CHECK_ERR(rmt_tx_register_event_callbacks(strip->rmt.channel, &cbs, strip));

    return rmt_enable(strip->rmt.channel);
}



static void IRAM_ATTR spi_tx_done_cb(spi_transaction_t *trans)
{
    ws2812_strip_t *strip = (ws2812_strip_t *)trans->user;
    atomic_store(&strip->tx_busy, false);
}

static void spi_encode_pixels(const uint8_t *pixel_data, size_t data_size, uint8_t *out_buf)
{
    for (size_t i = 0; i < data_size; i++) {
        uint8_t byte = pixel_data[i];
        uint32_t acc = 0;

        for (int bit = 7; bit >= 0; bit--) {
            acc <<= 3;
            acc |= (byte & (1U << bit)) ? 0b110U : 0b100U;
        }

        out_buf[0] = (uint8_t)(acc >> 16);
        out_buf[1] = (uint8_t)(acc >> 8);
        out_buf[2] = (uint8_t)(acc);
        out_buf += 3;
    }
}

esp_err_t ws2812_init_spi(ws2812_strip_t *strip, spi_host_device_t host, gpio_num_t gpio_num, size_t max_led_count)
{
    if (!strip || max_led_count == 0) return ESP_ERR_INVALID_ARG;
    memset(strip, 0, sizeof(ws2812_strip_t));
    strip->backend = WS2812_BACKEND_SPI;
    strip->spi.max_led_count = max_led_count;

    size_t buf_size = (max_led_count * 3 * 3) + WS2812_SPI_RESET_BYTES;
    strip->spi.dma_buf = heap_caps_calloc(1, buf_size, MALLOC_CAP_DMA);
    if (!strip->spi.dma_buf) {
        return ESP_ERR_NO_MEM;
    }

    spi_bus_config_t buscfg = {
        .mosi_io_num = gpio_num,
        .miso_io_num = -1,
        .sclk_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = (int)buf_size,
    };
    CHECK_ERR(spi_bus_initialize(host, &buscfg, SPI_DMA_CH_AUTO));

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = WS2812_SPI_CLOCK_HZ,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
        .post_cb = spi_tx_done_cb,
    };
    CHECK_ERR(spi_bus_add_device(host, &devcfg, &strip->spi.dev));

    atomic_init(&strip->tx_busy, false);
    return ESP_OK;
}


esp_err_t ws2812_send_async(ws2812_strip_t *strip, const uint8_t *pixel_data, size_t data_size)
{
    if (atomic_load(&strip->tx_busy)) {
        return ESP_ERR_INVALID_STATE;
    }

    if (strip->backend == WS2812_BACKEND_SPI) {
        if (data_size > strip->spi.max_led_count * 3) {
            return ESP_ERR_INVALID_SIZE;
        }

        if (strip->spi.trans_queued) {
            spi_transaction_t *ret_trans = NULL;
            CHECK_ERR(spi_device_get_trans_result(strip->spi.dev, &ret_trans, 0));
            strip->spi.trans_queued = false;
        }

        spi_encode_pixels(pixel_data, data_size, strip->spi.dma_buf);
        memset(strip->spi.dma_buf + (data_size * 3), 0, WS2812_SPI_RESET_BYTES);

        memset(&strip->spi.trans, 0, sizeof(strip->spi.trans));
        strip->spi.trans.length = (data_size * 3 + WS2812_SPI_RESET_BYTES) * 8;
        strip->spi.trans.tx_buffer = strip->spi.dma_buf;
        strip->spi.trans.user = strip;

        atomic_store(&strip->tx_busy, true);
        esp_err_t err = spi_device_queue_trans(strip->spi.dev, &strip->spi.trans, 0);
        if (err != ESP_OK) {
            atomic_store(&strip->tx_busy, false);
            return err;
        }
        strip->spi.trans_queued = true;
        return ESP_OK;
    }

    rmt_transmit_config_t tx_config = {
        .loop_count = 0,
    };

    atomic_store(&strip->tx_busy, true);
    esp_err_t err = rmt_transmit(strip->rmt.channel, &strip->rmt.encoder.base, pixel_data, data_size, &tx_config);
    if (err != ESP_OK) {
        atomic_store(&strip->tx_busy, false);
    }
    return err;
}

bool ws2812_is_busy(ws2812_strip_t *strip)
{
    return atomic_load(&strip->tx_busy);
}