#include "protocol_router.h"
#include <string.h>
#include <arpa/inet.h>
#include "app_controller.h"
#include "app_utils.h"

#define HEADER_SIZE 6

#define CMD_CODE(a, b, c) \
    (((uint32_t)(uint8_t)(a) << 16) | ((uint32_t)(uint8_t)(b) << 8) | (uint32_t)(uint8_t)(c))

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

        case CMD_CODE('W', 'S', 'Y'):
            if (payload_len != 1) return ESP_ERR_INVALID_SIZE;
            out_cmd->type = CMD_SET_SYNC;
            out_cmd->data.sync.enable = (payload[0] != 0);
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

        default:
            return ESP_ERR_NOT_SUPPORTED;
    }
}

esp_err_t protocol_router_process_tcp_frame(const uint8_t *frame, size_t len)
{
    if (frame == NULL || len < HEADER_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }

    if (frame[0] == 'F' || frame[0] == 'T') {
        // return tunnel_bridge_send(frame, len);
        return ESP_OK;
    }

    // local commands
    received_cmd_t cmd;
    CHECK_ERR(protocol_router_parse_frame(frame, len, &cmd));

    // add to queue
    CHECK_ERR(app_controller_post_cmd(&cmd));

    return ESP_OK;
}