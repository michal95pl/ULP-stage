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

void on_espnow_data_received(uint8_t buffer[], uint16_t length)
{
    protocol_router_process_espnow_frame(buffer, length);
}

#ifdef CONFIG_DEVICE_MOBILE
static void on_audio_sync_received(const uint8_t *payload, size_t len)
{
    
}
#endif


void app_main(void)
{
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
#else
    ESP_ERROR_CHECK(protocol_router_init(NULL));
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