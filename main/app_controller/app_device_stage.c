#include "app_device_handler.h"
#include "app_tunnel.h"
#include "stage_state.h"
#include "wifi_manager.h"
#include "esp_log.h"
#include "freertos/task.h"
#include "gui_manager.h"

static const char *TAG = "APP_STAGE";

#define STATUS_JSON_BUF_LEN 1024

typedef enum {
    SYNC_DISACTIVE,
    SYNC_CONNECTING,
    SYNC_ACTIVE
} sync_fsm_t;

static sync_fsm_t s_sync_state = SYNC_DISACTIVE;
static TickType_t s_sync_connect_start = 0;
static char s_status_json_buf[STATUS_JSON_BUF_LEN];

static led_effect_cfg_t *get_strip_by_index(uint8_t index)
{
    stage_state_t *st = stage_state_get();
    if (index < STAGE_DIGITAL_LED_COUNT) {
        return &st->addressable_strips[index];
    }
    uint8_t analog_idx = index - STAGE_DIGITAL_LED_COUNT;
    if (analog_idx < STAGE_ANALOG_LED_COUNT) {
        return &st->analog_strips[analog_idx];
    }
    return NULL;
}

static esp_err_t send_espnow_ssy(bool active)
{
    uint8_t frame[7] = {'S', 'S', 'Y', 0x00, 0x00, 0x01, active ? 0x01 : 0x00};
    return espnow_manager_send(frame, sizeof(frame));
}

static esp_err_t apply_sync_state(bool active)
{
    stage_state_t *st = stage_state_get();
    if (st != NULL) {
        st->synch = active;
    }
    s_sync_state = active ? SYNC_ACTIVE : SYNC_DISACTIVE;
    gui_set_sync_active(active);
    ESP_LOGI(TAG, "Sync state -> %s", active ? "ACTIVE" : "DISACTIVE");

    if (espnow_manager_is_connected()) {
        send_espnow_ssy(active);
    }

    uint8_t resp = active ? 0x01 : 0x00;
    return wifi_tcp_send("WSS", &resp, sizeof(resp));
}

static esp_err_t handle_set_sync(bool enable)
{
    ESP_LOGI(TAG, "CMD: Set sync = %d", enable);
    if (enable) {
        if (s_sync_state == SYNC_ACTIVE || espnow_manager_is_connected()) {
            return apply_sync_state(true);
        }
        ESP_LOGI(TAG, "Waiting for ESP-NOW peer to start sync...");
        s_sync_state = SYNC_CONNECTING;
        s_sync_connect_start = xTaskGetTickCount();
        return ESP_OK;
    }
    
    return apply_sync_state(false);
}

const char *app_device_get_who_payload(void)
{
    return "{\"hostName\":\"Stage_LED\",\"hostType\":\"STAGE_3_0\"}";
}

esp_err_t app_device_handle_read_status(void)
{
    int json_len = (int)stage_state_encode_json(s_status_json_buf, sizeof(s_status_json_buf));
    if (json_len < 0) {
        return ESP_ERR_INVALID_SIZE;
    }
    return app_tunnel_send_response("WST", (const uint8_t *)s_status_json_buf, (uint16_t)json_len);
}

esp_err_t app_device_handle_cmd(const received_cmd_t *cmd)
{
    led_effect_cfg_t *strip = NULL;

    switch (cmd->type) {
        case CMD_SET_SYNC:
            return handle_set_sync(cmd->data.sync.enable);

        case CMD_SET_BRIGHTNESS:
            strip = get_strip_by_index(cmd->data.brightness.index);
            if (strip == NULL) return ESP_ERR_INVALID_ARG;
            strip->brightness = cmd->data.brightness.value;
            return ESP_OK;

        case CMD_SET_SPEED:
            strip = get_strip_by_index(cmd->data.speed.index);
            if (strip == NULL) return ESP_ERR_INVALID_ARG;
            strip->speed_effect = cmd->data.speed.value;
            return ESP_OK;

        case CMD_SET_EFFECT:
            strip = get_strip_by_index(cmd->data.effect.index);
            if (strip == NULL) return ESP_ERR_INVALID_ARG;
            strip->effect = cmd->data.effect.effect_id;
            return ESP_OK;

        case CMD_SET_COLOR: {
            uint8_t raw_idx = cmd->data.color.index;
            bool is_color2 = (raw_idx >= 4);
            uint8_t strip_idx = is_color2 ? (raw_idx - 4) : raw_idx;

            strip = get_strip_by_index(strip_idx);
            if (strip == NULL) return ESP_ERR_INVALID_ARG;

            led_rgb_t *target = is_color2 ? &strip->color2 : &strip->color1;
            target->r = cmd->data.color.r;
            target->g = cmd->data.color.g;
            target->b = cmd->data.color.b;
            return ESP_OK;
        }

        case CMD_SET_EQ_GAIN: {
            uint8_t val = cmd->data.dsp_value.data;
            stage_state_get()->eq_gain = val;
            return ESP_OK;
        }

        case CMD_SET_EQ_DECAY: {
            uint8_t val = cmd->data.dsp_value.data;
            stage_state_get()->eq_peak_decay = val;
            return ESP_OK;
        }

        case CMD_SET_VU_GAIN: {
            uint8_t val = cmd->data.dsp_value.data;
            stage_state_get()->vu_gain = val;
            return ESP_OK;
        }

        case CMD_SET_VU_DECAY: {
            uint8_t val = cmd->data.dsp_value.data;
            stage_state_get()->vu_peak_decay = val;
            return ESP_OK;
        }

        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

void app_device_on_espnow_state(espnow_state_t state)
{
    if (state == ESPNOW_CONNECTED) {
        if (s_sync_state == SYNC_CONNECTING) {
            apply_sync_state(true);
        }
    } else {
        if (s_sync_state == SYNC_ACTIVE || s_sync_state == SYNC_CONNECTING) {
            apply_sync_state(false);
        }
    }
}

void app_device_check_timeout(TickType_t now)
{
    if (s_sync_state == SYNC_CONNECTING && (now - s_sync_connect_start) >= pdMS_TO_TICKS(APP_ESPNOW_CONNECT_TIMEOUT_MS)) {
        ESP_LOGW(TAG, "Sync connect timeout (%d ms)", APP_ESPNOW_CONNECT_TIMEOUT_MS);
        apply_sync_state(false);
    }
}

bool app_device_needs_espnow_host(void)
{
    return (s_sync_state == SYNC_CONNECTING || s_sync_state == SYNC_ACTIVE);
}

bool app_device_is_connecting(void)
{
    return (s_sync_state == SYNC_CONNECTING);
}