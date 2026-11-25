#include "pcm1808.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include <app_utils.h>

#define MCLK_PIN  GPIO_NUM_4
#define BCK_PIN   GPIO_NUM_5
#define WS_PIN    GPIO_NUM_6
#define DIN_PIN   GPIO_NUM_14

#define I2S_FRAMES_PER_CHUNK  512

static i2s_chan_handle_t s_rx_handle = NULL;
static TaskHandle_t s_rx_task_handle = NULL;
static i2s_rx_callback_t s_callback = NULL;

static int32_t s_dma_buf[I2S_FRAMES_PER_CHUNK * 2];
static int32_t s_left_buf[I2S_FRAMES_PER_CHUNK];
static int32_t s_right_buf[I2S_FRAMES_PER_CHUNK];

static void i2s_rx_task(void *arg) 
{
    size_t bytes_read = 0;

    while (true) {
        esp_err_t ret = i2s_channel_read(
            s_rx_handle,
            s_dma_buf,
            sizeof(s_dma_buf),
            &bytes_read,
            portMAX_DELAY
        );

        if (ret == ESP_OK && bytes_read == sizeof(s_dma_buf)) {

            // static uint32_t dbg_cnt = 0;
            // if (++dbg_cnt >= 200) {
            //     dbg_cnt = 0;
            //     printf("ret=%d, bytes=%u, raw0=0x%08lX, raw1=0x%08lX\n",
            //         ret, (unsigned)bytes_read, (unsigned long)s_dma_buf[0], (unsigned long)s_dma_buf[1]);
            // }

            for (size_t i = 0; i < I2S_FRAMES_PER_CHUNK; i++) {
                s_left_buf[i]  = s_dma_buf[2 * i]     >> 8;
                s_right_buf[i] = s_dma_buf[2 * i + 1] >> 8;
            }

            if (s_callback) {
                s_callback(s_left_buf, s_right_buf, I2S_FRAMES_PER_CHUNK);
            }
        } else {
            //TODO: throw error screen
        }
    }
}

esp_err_t pcm1808_init(i2s_rx_callback_t cb) 
{
    s_callback = cb;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 256;
    chan_cfg.auto_clear = true;

    CHECK_ERR(i2s_new_channel(&chan_cfg, NULL, &s_rx_handle));

    i2s_std_config_t std_cfg = {
        .clk_cfg = {
            .sample_rate_hz = 96000,
            .clk_src = I2S_CLK_SRC_DEFAULT,
            .mclk_multiple = I2S_MCLK_MULTIPLE_384,
        },
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        ),
        .gpio_cfg = {
            .mclk = MCLK_PIN,
            .bclk = BCK_PIN,
            .ws   = WS_PIN,
            .dout = I2S_GPIO_UNUSED,
            .din  = DIN_PIN,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv   = false,
            },
        },
    };

    std_cfg.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
    std_cfg.slot_cfg.ws_width = I2S_SLOT_BIT_WIDTH_32BIT;

    CHECK_ERR(i2s_channel_init_std_mode(s_rx_handle, &std_cfg));
    CHECK_ERR(i2s_channel_enable(s_rx_handle));

    BaseType_t res = xTaskCreate(
        i2s_rx_task,
        "i2s_task",
        4096,
        NULL,
        5,
        &s_rx_task_handle
    );
    return (res == pdPASS) ? ESP_OK : ESP_FAIL;
}