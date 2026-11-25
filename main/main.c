#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "wifi_manager.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "ws2812.h"
#include "pcm1808.h"
#include <math.h>
#include "protocol_router.h"
#include "app_controller.h"

#define LED_COUNT 3
#define LED_GPIO GPIO_NUM_46

#define MAX_24BIT_VAL  8388607.0f

void on_wifi_state_changed(wifi_app_status_t status) 
{
    if (status == WIFI_APP_CONNECTED) {
        wifi_tcp_send("WHO", (const uint8_t *)WHO_PAYLOAD, sizeof(WHO_PAYLOAD) - 1);
        printf("Connected\n");
    } else if (status == WIFI_APP_DISCONNECTED) {
        printf("Disconnected\n");
    }
}

void on_wifi_data_received(uint8_t buffer[], uint16_t length)
{
    protocol_router_process_tcp_frame(buffer, length);
}

// static ws2812_strip_t strip;
// static uint8_t led_buffer[LED_COUNT * 3];

// static void set_pixel_rgb(uint8_t *buf, size_t index, uint8_t r, uint8_t g, uint8_t b)
// {
//     buf[index * 3 + 0] = g;
//     buf[index * 3 + 1] = r;
//     buf[index * 3 + 2] = b;
// }


// static volatile int32_t s_peak_l = 0;
// static volatile int32_t s_peak_r = 0;

// static void on_audio_received(const int32_t *left, const int32_t *right, size_t count)
// {
//     int32_t max_l = 0;
//     int32_t max_r = 0;
//     for (size_t i = 0; i < count; i++) {
//         int32_t abs_l = (left[i]  < 0) ? -left[i]  : left[i];
//         int32_t abs_r = (right[i] < 0) ? -right[i] : right[i];

//         if (abs_l > max_l) max_l = abs_l;
//         if (abs_r > max_r) max_r = abs_r;
//     }
//     if (max_l > s_peak_l) s_peak_l = max_l;
//     if (max_r > s_peak_r) s_peak_r = max_r;
// }

void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_ERROR_CHECK(wifi_init(on_wifi_state_changed, on_wifi_data_received));

    ESP_ERROR_CHECK(app_controller_init());

    // ESP_ERROR_CHECK(ws2812_init(&strip, LED_GPIO));

    // ESP_ERROR_CHECK(pcm1808_init(on_audio_received));

    while (1) {
        // int32_t l = s_peak_l;
        // int32_t r = s_peak_r;
        // s_peak_l = 0;
        // s_peak_r = 0;

        // float pct_l = (l * 100.0f) / MAX_24BIT_VAL;
        // float pct_r = (r * 100.0f) / MAX_24BIT_VAL;

        // float db_l = (l > 0) ? (20.0f * log10f((float)l / MAX_24BIT_VAL)) : -96.0f;
        // float db_r = (r > 0) ? (20.0f * log10f((float)r / MAX_24BIT_VAL)) : -96.0f;

        // printf("L: %.1f%% (%.1f dB) | R: %.1f%% (%.1f dB)\n", pct_l, db_l, pct_r, db_r);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}