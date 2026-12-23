#include "app_tunnel.h"

#include <string.h>
#include <arpa/inet.h>
#include "esp_log.h"
#include "freertos/task.h"
#include "app_utils.h"

#include "gui_manager.h"

#define ESPNOW_MAX_FRAME_SIZE 3666

static const char *TAG = "APP_TUNNEL";

typedef enum {
    TUNNEL_CLOSED,
    TUNNEL_CONNECTING,
    TUNNEL_PROXYING, // host
    TUNNEL_TUNNELING
} tunnel_fsm_t;

static tunnel_fsm_t s_tunnel_state = TUNNEL_CLOSED;
static TickType_t   s_connect_start = 0;

static esp_err_t send_espnow_stm(bool active)
{
    uint8_t frame[7] = {'S', 'T', 'M', 0x00, 0x00, 0x01, active ? 0x01 : 0x00};
    return espnow_manager_send(frame, sizeof(frame));
}

static void set_tunnel_state(tunnel_fsm_t new_state)
{
    s_tunnel_state = new_state;

    uint8_t gui_st = 0;
    if (new_state == TUNNEL_PROXYING) {
        gui_st = 1;
    } else if (new_state == TUNNEL_TUNNELING) {
        gui_st = 2;
    }
    gui_set_tunnel_state(gui_st);
}

static void fail_tunnel(const char *err_msg)
{
    ESP_LOGE(TAG, "Tunnel failed/closed: %s", err_msg ? err_msg : "unknown");
    set_tunnel_state(TUNNEL_CLOSED);

    if (err_msg != NULL) {
        wifi_tcp_send("WCE", (const uint8_t *)err_msg, strlen(err_msg));
    }
    uint8_t resp = 0x00;
    wifi_tcp_send("WCS", &resp, sizeof(resp));
}

static esp_err_t complete_tunnel_open(void)
{
    CHECK_ERR(send_espnow_stm(true));
    set_tunnel_state(TUNNEL_PROXYING);
    ESP_LOGI(TAG, "Tunnel OPENED (state -> TUNNEL_PROXYING)");
    uint8_t resp = 0x01;
    return wifi_tcp_send("WCS", &resp, sizeof(resp));
}

esp_err_t app_tunnel_send_response(const char cmd[3], const uint8_t *payload, uint16_t payload_len)
{
    if (s_tunnel_state == TUNNEL_TUNNELING) {
        if (!espnow_manager_is_connected()) {
            return ESP_ERR_INVALID_STATE;
        }

        size_t total_len = 6 + payload_len;
        if (total_len > ESPNOW_MAX_FRAME_SIZE) {
            return ESP_ERR_INVALID_SIZE;
        }

        static uint8_t s_tx_buf[ESPNOW_MAX_FRAME_SIZE];
        char prefix = cmd[0];
        if (prefix == 'W') {
            prefix = 'F';
        } else if (prefix == 'R') {
            prefix = 'T';
        }
        s_tx_buf[0] = (uint8_t)prefix;
        s_tx_buf[1] = (uint8_t)cmd[1];
        s_tx_buf[2] = (uint8_t)cmd[2];
        s_tx_buf[3] = 0x00;

        uint16_t net_len = htons(payload_len);
        memcpy(&s_tx_buf[4], &net_len, sizeof(uint16_t));

        if (payload != NULL && payload_len > 0) {
            memcpy(&s_tx_buf[6], payload, payload_len);
        }

        return espnow_manager_send(s_tx_buf, total_len);
    }

    return wifi_tcp_send(cmd, payload, payload_len);
}

esp_err_t app_tunnel_create(void)
{
    ESP_LOGI(TAG, "CMD: Tunnel create requested");
    if (s_tunnel_state == TUNNEL_PROXYING) {
        ESP_LOGI(TAG, "Tunnel already open");
        uint8_t resp = 0x01;
        return wifi_tcp_send("WCS", &resp, sizeof(resp));
    }

    if (espnow_manager_is_connected()) {
        return complete_tunnel_open();
    }

    ESP_LOGI(TAG, "Waiting for ESP-NOW peer to open tunnel...");
    set_tunnel_state(TUNNEL_CONNECTING);
    s_connect_start = xTaskGetTickCount();
    return ESP_OK;
}

esp_err_t app_tunnel_close(void)
{
    ESP_LOGI(TAG, "CMD: Tunnel close requested");
    if (s_tunnel_state == TUNNEL_PROXYING && espnow_manager_is_connected()) {
        send_espnow_stm(false);
    }

    set_tunnel_state(TUNNEL_CLOSED);
    uint8_t resp = 0x00;
    return wifi_tcp_send("WCS", &resp, sizeof(resp));
}

void app_tunnel_set_tunneling_mode(bool active)
{
    set_tunnel_state(active ? TUNNEL_TUNNELING : TUNNEL_CLOSED);
    wifi_tcp_set_connections_enabled(!active);
}

void app_tunnel_on_espnow_state(espnow_state_t state)
{
    if (state == ESPNOW_CONNECTED) {
        if (s_tunnel_state == TUNNEL_CONNECTING) {
            complete_tunnel_open();
        }
    } else {
        if (s_tunnel_state == TUNNEL_PROXYING) {
            fail_tunnel("Tunnel link lost");
        } else if (s_tunnel_state == TUNNEL_TUNNELING) {
            set_tunnel_state(TUNNEL_CLOSED);
            wifi_tcp_set_connections_enabled(true);
        }
    }
}

void app_tunnel_on_wifi_disconnected(void)
{
    if (s_tunnel_state == TUNNEL_PROXYING || s_tunnel_state == TUNNEL_CONNECTING) {
        ESP_LOGW(TAG, "Closing active/pending tunnel due to TCP disconnect");
        if (s_tunnel_state == TUNNEL_PROXYING && espnow_manager_is_connected()) {
            send_espnow_stm(false);
        }
        set_tunnel_state(TUNNEL_CLOSED);
    }
}

void app_tunnel_check_timeout(TickType_t now)
{
    if (s_tunnel_state == TUNNEL_CONNECTING &&
        (now - s_connect_start) >= pdMS_TO_TICKS(APP_ESPNOW_CONNECT_TIMEOUT_MS)) {
        ESP_LOGW(TAG, "Tunnel connect timeout (%d ms)", APP_ESPNOW_CONNECT_TIMEOUT_MS);
        fail_tunnel("Peer unreachable");
    }
}

bool app_tunnel_needs_espnow_host(void)
{
    return (s_tunnel_state == TUNNEL_CONNECTING || s_tunnel_state == TUNNEL_PROXYING);
}

bool app_tunnel_is_connecting(void)
{
    return (s_tunnel_state == TUNNEL_CONNECTING);
}

int app_tunnel_get_state(void)
{
    return (int)s_tunnel_state;
}