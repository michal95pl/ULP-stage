#include "protocol_router.h"
#include <string.h>
#include <arpa/inet.h>
#include "app_controller.h"
#include "app_utils.h"
#include "espnow_manager.h"

#define HEADER_SIZE 6

#define CMD_CODE(a, b, c) \
    (((uint32_t)(uint8_t)(a) << 16) | ((uint32_t)(uint8_t)(b) << 8) | (uint32_t)(uint8_t)(c))

static audio_cb_t s_audio_cb = NULL;

esp_err_t protocol_router_parse_frame(const uint8_t *frame, size_t len, received_cmd_t *out_cmd)
{
    if (frame == NULL || out_cmd == NULL) 
    {
        return ESP_ERR_INVALID_ARG;
    }

    if (len < HEADER_SIZE) 
    {
        return ESP_ERR_INVALID_SIZE;
    }

    uint16_t net_len = 0;
    memcpy(&net_len, &frame[4], sizeof(uint16_t));
    uint16_t payload_len = ntohs(net_len);

    if ((size_t)HEADER_SIZE + payload_len != len) 
    {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint8_t *payload = &frame[HEADER_SIZE];
    uint32_t cmd_id = CMD_CODE(frame[0], frame[1], frame[2]);

    memset(out_cmd, 0, sizeof(*out_cmd));

    switch (cmd_id) 
    {
        case CMD_CODE('R', 'S', 'T'):
            if (payload_len != 0) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_READ_STATUS;
            return ESP_OK;

        case CMD_CODE('W', 'S', 'B'):
            if (payload_len != 2) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_BRIGHTNESS;
            out_cmd->data.brightness.index = payload[0];
            out_cmd->data.brightness.value = payload[1];
            return ESP_OK;

        case CMD_CODE('W', 'S', 'S'):
            if (payload_len != 2) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_SPEED;
            out_cmd->data.speed.index = payload[0];
            out_cmd->data.speed.value = payload[1];
            return ESP_OK;

        case CMD_CODE('W', 'S', 'E'):
            if (payload_len != 2) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_EFFECT;
            out_cmd->data.effect.index = payload[0];
            out_cmd->data.effect.effect_id = payload[1];
            return ESP_OK;

        case CMD_CODE('W', 'S', 'C'):
            if (payload_len != 4) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_COLOR;
            out_cmd->data.color.index = payload[0];
            out_cmd->data.color.r = payload[1];
            out_cmd->data.color.g = payload[2];
            out_cmd->data.color.b = payload[3];
            return ESP_OK;

        case CMD_CODE('W', 'T', 'C'):
            if (payload_len != 0) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_TUNNEL_CREATE;
            return ESP_OK;

        case CMD_CODE('W', 'T', 'D'):
            if (payload_len != 0) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_TUNNEL_CLOSE;
            return ESP_OK;

        case CMD_CODE('S', 'T', 'M'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SYNC_TUNNEL_MODE;
            out_cmd->data.tunnel.active = (payload[0] != 0);
            return ESP_OK;


        #ifdef CONFIG_DEVICE_STAGE
        case CMD_CODE('W', 'S', 'Y'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_SYNC;
            out_cmd->data.sync.enable = (payload[0] != 0);
            return ESP_OK;

        case CMD_CODE('W', 'E', 'G'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_EQ_GAIN;
            out_cmd->data.dsp_value.data = payload[0];
            return ESP_OK;

        case CMD_CODE('W', 'E', 'D'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_EQ_DECAY;
            out_cmd->data.dsp_value.data = payload[0];
            return ESP_OK;

        case CMD_CODE('W', 'V', 'G'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_VU_GAIN;
            out_cmd->data.dsp_value.data = payload[0];
            return ESP_OK;

        case CMD_CODE('W', 'V', 'D'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_VU_DECAY;
            out_cmd->data.dsp_value.data = payload[0];
            return ESP_OK;

        #elif defined(CONFIG_DEVICE_MOBILE)
        case CMD_CODE('W', 'D', 'T'): {
            if (payload_len < 1) return ESP_ERR_INVALID_SIZE;
            size_t text_len = payload_len - 1;
            if (text_len >= MOBILE_DISPLAY_TEXT_MAX_LEN) {
                return ESP_ERR_INVALID_SIZE;
            }
            out_cmd->type = CMD_SET_DISPLAY_TEXT;
            out_cmd->data.display_text.display_id = payload[0];
            if (text_len > 0) {
                memcpy(out_cmd->data.display_text.text, &payload[1], text_len);
            }
            out_cmd->data.display_text.text[text_len] = '\0';
            return ESP_OK;
        }
        case CMD_CODE('R', 'D', 'F'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_READ_DISPLAY_FRAME;
            out_cmd->data.read_display_frame.display_id = payload[0];
            return ESP_OK;

        case CMD_CODE('S', 'S', 'Y'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SYNC_MODE;
            out_cmd->data.flag.active = (payload[0] != 0);
            return ESP_OK;

        case CMD_CODE('W', 'D', 'C'):
            if (payload_len != 4) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_DISPLAY_COLOR;
            out_cmd->data.color.index = payload[0];
            out_cmd->data.color.r = payload[1];
            out_cmd->data.color.g = payload[2];
            out_cmd->data.color.b = payload[3];
            return ESP_OK;

        case CMD_CODE('W', 'D', 'X'):
            if (payload_len != 4) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_DISPLAY_TEXT_COLOR;
            out_cmd->data.color.index = payload[0];
            out_cmd->data.color.r = payload[1];
            out_cmd->data.color.g = payload[2];
            out_cmd->data.color.b = payload[3];
            return ESP_OK;

        case CMD_CODE('W', 'B', 'D'):
            if (payload_len != 2) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_BIND;
            out_cmd->data.bind.index = payload[0];
            out_cmd->data.bind.effect_id = payload[1];
            return ESP_OK;

        case CMD_CODE('W', 'B', 'C'):
            if (payload_len != 4) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_BIND_COLOR;
            out_cmd->data.color.index = payload[0];
            out_cmd->data.color.r = payload[1];
            out_cmd->data.color.g = payload[2];
            out_cmd->data.color.b = payload[3];
            return ESP_OK;

        case CMD_CODE('W', 'B', 'E'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_BIND_ENABLE;
            out_cmd->data.flag.active = (payload[0] != 0);
            return ESP_OK;
        #endif

        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

static esp_err_t validate_frame(const uint8_t *frame, size_t len, uint16_t *out_payload_len)
{
    if (frame == NULL || len < HEADER_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t net_len = 0;
    memcpy(&net_len, &frame[4], sizeof(uint16_t));
    uint16_t payload_len = ntohs(net_len);

    if ((size_t)HEADER_SIZE + payload_len != len) {
        return ESP_ERR_INVALID_SIZE;
    }

    *out_payload_len = payload_len;
    return ESP_OK;
}

static esp_err_t route_local_frame(uint8_t *frame, size_t len, uint16_t payload_len)
{
#ifdef CONFIG_DEVICE_MOBILE
    if (frame[0] == 'W' && frame[1] == 'D' && frame[2] == 'F') {
        const uint8_t *payload = &frame[HEADER_SIZE];
        return mobile_state_set_display_frames(&payload[1], payload_len - 1);
    }
#endif

    received_cmd_t cmd;
    CHECK_ERR(protocol_router_parse_frame(frame, len, &cmd));
    CHECK_ERR(app_controller_post_cmd(&cmd));
    return ESP_OK;
}

esp_err_t protocol_router_process_tcp_frame(uint8_t *frame, size_t len)
{
    uint16_t payload_len = 0;
    CHECK_ERR(validate_frame(frame, len, &payload_len));

    if (frame[0] == 'F' || frame[0] == 'T') {
        if (!espnow_manager_is_connected()) {
            return ESP_ERR_INVALID_STATE;
        }
        frame[0] = (frame[0] == 'F') ? 'W' : 'R';
        return espnow_manager_send(frame, (uint16_t)len);
    }

    return route_local_frame(frame, len, payload_len);
}

esp_err_t protocol_router_process_espnow_frame(uint8_t *frame, size_t len)
{
    uint16_t payload_len = 0;
    CHECK_ERR(validate_frame(frame, len, &payload_len));

    if (frame[0] == 'F' || frame[0] == 'T') {
        char cmd[3] = { (char)frame[0], (char)frame[1], (char)frame[2] };
        const uint8_t *payload = (payload_len > 0) ? &frame[HEADER_SIZE] : NULL;
        return wifi_tcp_send(cmd, payload, payload_len);
    }
#ifdef CONFIG_DEVICE_MOBILE
    if (frame[0] == 'S' && frame[1] == 'A' && frame[2] == 'D') {
        if (s_audio_cb != NULL) {
            s_audio_cb(&frame[HEADER_SIZE], payload_len);
        }
        return ESP_OK;
    }
#endif
    return route_local_frame(frame, len, payload_len);
}

esp_err_t protocol_router_init(audio_cb_t audio_cb)
{
    s_audio_cb = audio_cb;
    return ESP_OK;
}