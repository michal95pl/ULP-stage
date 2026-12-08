#include "app_controller.h"
#include "app_tunnel.h"
#include "app_device_handler.h"

#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "gui_manager.h"

static const char *TAG = "APP_CTRL";

#define APP_QUEUE_LEN 16

typedef enum {
    APP_EVT_CMD,
    APP_EVT_ESPNOW_STATE,
    APP_EVT_WIFI_STATE,
} app_event_type_t;

typedef struct {
    app_event_type_t type;
    union {
        received_cmd_t cmd;
        espnow_state_t espnow_state;
        wifi_state_t   wifi_state;
    } payload;
} app_event_t;

static QueueHandle_t s_event_queue = NULL;

static void sync_espnow_host_role(void)
{
    static bool s_host_active = false;
    bool need_host = app_tunnel_needs_espnow_host() || app_device_needs_espnow_host();
    if (need_host != s_host_active) {
        s_host_active = need_host;
        espnow_manager_set_host(need_host);
    }
}

static esp_err_t handle_protocol_cmd(const received_cmd_t *cmd)
{
    if (cmd == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Handling cmd=%d (tunnel_state=%d)", cmd->type, app_tunnel_get_state());

    switch (cmd->type) {
        case CMD_READ_STATUS:
            return app_device_handle_read_status();

        case CMD_TUNNEL_CREATE:
            return app_tunnel_create();

        case CMD_TUNNEL_CLOSE:
            return app_tunnel_close();

        case CMD_SYNC_TUNNEL_MODE:
            app_tunnel_set_tunneling_mode(cmd->data.tunnel.active);
            if (cmd->data.tunnel.active) {
                const char *who = app_device_get_who_payload();
                app_tunnel_send_response("WHO", (const uint8_t *)who, strlen(who));
            }
            return ESP_OK;

        default:
            return app_device_handle_cmd(cmd);
    }
}

static void handle_wifi_state(wifi_state_t state)
{
    gui_set_wifi_connected(state == WIFI_APP_CONNECTED);

    if (state == WIFI_APP_CONNECTED) {
        ESP_LOGI(TAG, "Wi-Fi TCP client connected -> sending WHO");
        const char *who = app_device_get_who_payload();
        wifi_tcp_send("WHO", (const uint8_t *)who, strlen(who));
    } else {
        ESP_LOGW(TAG, "Wi-Fi TCP client disconnected");
        app_tunnel_on_wifi_disconnected();
    }
}

static void handle_espnow_state(espnow_state_t state)
{
    gui_set_espnow_connected(state == ESPNOW_CONNECTED);

    ESP_LOGI(TAG, "ESP-NOW link %s", (state == ESPNOW_CONNECTED) ? "CONNECTED" : "DISCONNECTED");
    app_tunnel_on_espnow_state(state);
    app_device_on_espnow_state(state);
}

static void app_controller_task(void *pvParameters)
{
    app_event_t evt;
    while (1) {
        bool is_connecting = app_tunnel_is_connecting() || app_device_is_connecting();
        TickType_t wait_ticks = is_connecting ? pdMS_TO_TICKS(200) : portMAX_DELAY;

        if (xQueueReceive(s_event_queue, &evt, wait_ticks) == pdTRUE) {
            switch (evt.type) {
                case APP_EVT_CMD:
                    handle_protocol_cmd(&evt.payload.cmd);
                    break;
                case APP_EVT_ESPNOW_STATE:
                    handle_espnow_state(evt.payload.espnow_state);
                    break;
                case APP_EVT_WIFI_STATE:
                    handle_wifi_state(evt.payload.wifi_state);
                    break;
                default:
                    break;
            }
        }

        TickType_t now = xTaskGetTickCount();
        app_tunnel_check_timeout(now);
        app_device_check_timeout(now);
        sync_espnow_host_role();
    }
}

esp_err_t app_controller_init(void)
{
    s_event_queue = xQueueCreate(APP_QUEUE_LEN, sizeof(app_event_t));
    if (s_event_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    BaseType_t ok = xTaskCreate(app_controller_task, "app_ctrl", 4096, NULL, 4, NULL);
    return (ok == pdPASS) ? ESP_OK : ESP_FAIL;
}

esp_err_t app_controller_post_cmd(const received_cmd_t *cmd)
{
    if (s_event_queue == NULL) return ESP_ERR_INVALID_STATE;
    if (cmd == NULL) return ESP_ERR_INVALID_ARG;

    app_event_t evt = { .type = APP_EVT_CMD, .payload.cmd = *cmd };
    return (xQueueSend(s_event_queue, &evt, 0) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t app_controller_post_espnow_state(espnow_state_t state)
{
    if (s_event_queue == NULL) return ESP_ERR_INVALID_STATE;

    app_event_t evt = { .type = APP_EVT_ESPNOW_STATE, .payload.espnow_state = state };
    return (xQueueSend(s_event_queue, &evt, 0) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t app_controller_post_wifi_state(wifi_state_t state)
{
    if (s_event_queue == NULL) return ESP_ERR_INVALID_STATE;

    app_event_t evt = { .type = APP_EVT_WIFI_STATE, .payload.wifi_state = state };
    return (xQueueSend(s_event_queue, &evt, 0) == pdTRUE) ? ESP_OK : ESP_ERR_TIMEOUT;
}