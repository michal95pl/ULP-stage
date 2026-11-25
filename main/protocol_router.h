#pragma once

#include <stdint.h>
#include "esp_err.h"
#include <stdbool.h>

/**
 * @brief Supported protocol command types.
 */
typedef enum {
    CMD_NONE = 0,
    CMD_READ_STATUS,
    CMD_SET_SYNC,
    CMD_SET_BRIGHTNESS,
    CMD_SET_SPEED,
    CMD_SET_EFFECT,
    CMD_SET_COLOR,
    CMD_TUNNEL_CREATE,
    CMD_TUNNEL_CLOSE,
} received_cmd_type_t;

/**
 * @brief Decoded command containing type and payload.
 */
typedef struct {
    received_cmd_type_t type;
    union {
        struct {
            bool enable;
        } sync;
        struct {
            uint8_t index;
            uint8_t value;
        } brightness;
        struct {
            uint8_t index;
            uint8_t value;
        } speed;
        struct {
            uint8_t index;
            uint8_t effect_id;
        } effect;
        struct {
            uint8_t index;
            uint8_t r;
            uint8_t g;
            uint8_t b;
        } color;
    } data;
} received_cmd_t;

/**
 * @brief Default JSON payload for device identification (WHO).
 */
static const char WHO_PAYLOAD[] = "{\"hostName\":\"Stage_LED\",\"hostType\":\"STAGE_3_0\"}";

/**
 * @brief Processes a complete frame received over a TCP connection.
 *
 * Frames starting with 'F' or 'T' are forwarded to the tunnel bridge,
 * while all other frames are parsed as local commands and posted to the
 * app controller queue
 *
 * @param[in] frame Pointer to the buffer containing the complete frame (6-byte header + payload).
 * @param[in] len   Total length of the frame in bytes.
 *
 * @return
 * - `ESP_OK` on successful processing or forwarding to the tunnel,
 * - `ESP_ERR_INVALID_ARG` if `frame` is NULL or `len` is less than 6 bytes,
 * - `ESP_ERR_INVALID_SIZE` if the header length does not match `len` or the payload size is invalid,
 * - `ESP_ERR_NOT_SUPPORTED` if the 3-character command code is unknown,
 * - any other `esp_err_t` error code returned by the application controller queue.
 */
esp_err_t protocol_router_process_tcp_frame(const uint8_t *frame, size_t len);