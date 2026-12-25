// main/app_controller/app_device_mobile.c
#include "app_device_handler.h"
#include "app_tunnel.h"
#include "mobile_state.h"
#include <string.h>
#include "gui_manager.h"

#define STATUS_JSON_BUF_LEN           1024
#define MOBILE_IDX_STRIP              0
#define MOBILE_IDX_DISPLAY            1

static char s_status_json_buf[STATUS_JSON_BUF_LEN];

static esp_err_t handle_read_display_frame(uint8_t display_id)
{
    static uint8_t tx_buf[1 + MOBILE_DISPLAY_MAX_FRAME_BYTES];
    tx_buf[0] = display_id;

    size_t frame_len = mobile_state_get_display_frames(&tx_buf[1], MOBILE_DISPLAY_MAX_FRAME_BYTES);
    if (frame_len == 0) {
        return ESP_ERR_NOT_FOUND;
    }
    return app_tunnel_send_response("WDF", tx_buf, (uint16_t)(1 + frame_len));
}

const char *app_device_get_who_payload(void)
{
    return "{\"hostName\":\"Mobile_LED\",\"hostType\":\"MOBILE_2_5\"}";
}

esp_err_t app_device_handle_read_status(void)
{
    int json_len = (int)mobile_state_encode_json(s_status_json_buf, sizeof(s_status_json_buf));
    if (json_len < 0) {
        return ESP_ERR_INVALID_SIZE;
    }
    return app_tunnel_send_response("WST", (const uint8_t *)s_status_json_buf, (uint16_t)json_len);
}

esp_err_t app_device_handle_cmd(const received_cmd_t *cmd)
{
    mobile_state_t *st = mobile_state_get();

    switch (cmd->type) {
        case CMD_SET_BRIGHTNESS:
            if (cmd->data.brightness.index == MOBILE_IDX_STRIP) {
                st->strip_data.brightness = cmd->data.brightness.value;
                return ESP_OK;
            } else if (cmd->data.brightness.index == MOBILE_IDX_DISPLAY) {
                st->display_data.display_brightness = cmd->data.brightness.value;
                return ESP_OK;
            }
            return ESP_ERR_INVALID_ARG;

        case CMD_SET_SPEED:
            if (cmd->data.speed.index == MOBILE_IDX_STRIP) {
                st->strip_data.speed_effect = cmd->data.speed.value;
                return ESP_OK;
            } else if (cmd->data.speed.index == MOBILE_IDX_DISPLAY) {
                st->display_data.text_speed = cmd->data.speed.value;
                return ESP_OK;
            }
            return ESP_ERR_INVALID_ARG;

        case CMD_SET_EFFECT:
            if (cmd->data.effect.index == MOBILE_IDX_STRIP) {
                st->strip_data.effect = (uint8_t)cmd->data.effect.effect_id;
                return ESP_OK;
            } else if (cmd->data.effect.index == MOBILE_IDX_DISPLAY) {
                st->display_data.display_effect = (mobile_display_effect_t)cmd->data.effect.effect_id;
                return ESP_OK;
            }
            return ESP_ERR_INVALID_ARG;

        case CMD_SET_COLOR:
            if (cmd->data.color.index == 0) {
                st->strip_data.color1.r = cmd->data.color.r;
                st->strip_data.color1.g = cmd->data.color.g;
                st->strip_data.color1.b = cmd->data.color.b;
                return ESP_OK;
            } else if (cmd->data.color.index == 1) {
                st->strip_data.color2.r = cmd->data.color.r;
                st->strip_data.color2.g = cmd->data.color.g;
                st->strip_data.color2.b = cmd->data.color.b;
                return ESP_OK;
            }
            return ESP_ERR_INVALID_ARG;

        case CMD_SET_DISPLAY_TEXT:
            strncpy(st->display_data.display_text, cmd->data.display_text.text, MOBILE_DISPLAY_TEXT_MAX_LEN - 1);
            st->display_data.display_text[MOBILE_DISPLAY_TEXT_MAX_LEN - 1] = '\0';
            return ESP_OK;

        case CMD_SET_DISPLAY_COLOR:
            st->display_data.eq_color.r = cmd->data.color.r;
            st->display_data.eq_color.g = cmd->data.color.g;
            st->display_data.eq_color.b = cmd->data.color.b;
            return ESP_OK;

        case CMD_SET_DISPLAY_TEXT_COLOR:
            st->display_data.text_color.r = cmd->data.color.r;
            st->display_data.text_color.g = cmd->data.color.g;
            st->display_data.text_color.b = cmd->data.color.b;
            return ESP_OK;

        case CMD_READ_DISPLAY_FRAME:
            return handle_read_display_frame(cmd->data.read_display_frame.display_id);

        case CMD_SYNC_MODE:
        {
            bool active = cmd->data.flag.active;
            st->synch = active;
            gui_set_sync_active(active);
            uint8_t resp = active ? 0x01 : 0x00;
            return app_tunnel_send_response("WSS", &resp, sizeof(resp));
            return ESP_OK;
        }

        case CMD_SET_BIND:
        {
            uint8_t idx = cmd->data.bind.index;
            st->binds[idx] = cmd->data.bind.effect_id;
            return ESP_OK;
        }

        case CMD_SET_BIND_COLOR:
        {
            uint8_t idx = cmd->data.color.index;
            st->bind_colors[idx].r = cmd->data.color.r;
            st->bind_colors[idx].g = cmd->data.color.g;
            st->bind_colors[idx].b = cmd->data.color.b;
            return ESP_OK;
        }

        case CMD_SET_BIND_ENABLE:
            st->binds_enabled = cmd->data.flag.active;
            return ESP_OK;

        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

void app_device_on_espnow_state(espnow_state_t state)
{
    if (state != ESPNOW_CONNECTED) {
        mobile_state_get()->synch = false;
        gui_set_sync_active(false);
        uint8_t resp = 0x00;
        app_tunnel_send_response("WSS", &resp, sizeof(resp));
    }
}

void app_device_check_timeout(TickType_t now) { (void)now; }
bool app_device_needs_espnow_host(void) { return false; }
bool app_device_is_connecting(void) { return false; }