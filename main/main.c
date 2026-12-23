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
#include "espnow_manager.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "oled_display.h"
#include "gui_manager.h"


#ifdef CONFIG_DEVICE_STAGE
#include "audio_dsp.h"
#include "led_stage_task.h"
#elif CONFIG_DEVICE_MOBILE
#include "led_mobile_task.h"
#endif

#define OLED_SDA_PIN GPIO_NUM_7
#define OLED_SCL_PIN GPIO_NUM_6

void on_wifi_state_changed(wifi_state_t status) 
{
    app_controller_post_wifi_state(status);
}

void on_espnow_state(espnow_state_t state) 
{
    app_controller_post_espnow_state(state);
}

void on_tcp_data_received(uint8_t buffer[], uint16_t length)
{
    protocol_router_process_tcp_frame(buffer, length);
}

void on_espnow_data_received(const uint8_t buffer[], uint16_t length)
{
    protocol_router_process_espnow_frame(buffer, length);
}

#ifdef CONFIG_DEVICE_MOBILE
static void on_audio_sync_received(const uint8_t *payload, size_t len)
{
    led_mobile_task_update_audio(payload, len);
}
#endif

#ifdef CONFIG_DEVICE_STAGE
static void on_pcm1808_received(const int32_t *left, const int32_t *right, size_t frames)
{
    audio_dsp_process_samples(left, right, frames);
}
#endif

void app_main(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_NUM_0,
        .scl_io_num = OLED_SCL_PIN,
        .sda_io_num = OLED_SDA_PIN,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus_handle = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &bus_handle));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x3C,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t oled_dev_handle = NULL;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &oled_dev_handle));

    ESP_ERROR_CHECK(oled_init(oled_dev_handle));

    gui_manager_init();


    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_ERROR_CHECK(app_controller_init());

#ifdef CONFIG_DEVICE_MOBILE
    ESP_ERROR_CHECK(protocol_router_init(on_audio_sync_received));
    ESP_ERROR_CHECK(led_mobile_task_start());
#else
    ESP_ERROR_CHECK(protocol_router_init(NULL));
    ESP_ERROR_CHECK(led_stage_task_start());
#endif

#ifdef CONFIG_DEVICE_STAGE
    audio_dsp_init();
    ESP_ERROR_CHECK(pcm1808_init(on_pcm1808_received));
#endif

    ESP_ERROR_CHECK(wifi_init(on_wifi_state_changed, on_tcp_data_received));

    uint8_t ap_mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_AP, ap_mac));
    ESP_LOGI("MAIN", "SoftAP MAC: %02X:%02X:%02X:%02X:%02X:%02X",
             ap_mac[0], ap_mac[1], ap_mac[2], ap_mac[3], ap_mac[4], ap_mac[5]);

    ESP_ERROR_CHECK(espnow_manager_init(on_espnow_state, on_espnow_data_received));

    while (1) {

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}