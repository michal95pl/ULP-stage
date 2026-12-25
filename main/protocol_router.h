#pragma once

#include <stdint.h>
#include "esp_err.h"
#include <stdbool.h>

#include "sdkconfig.h"

#ifdef CONFIG_DEVICE_MOBILE
#include "mobile_state.h"
#endif

/**
 * @brief Supported protocol command types.
 */
typedef enum {
    CMD_READ_STATUS,
    CMD_SET_BRIGHTNESS,
    CMD_SET_SPEED,
    CMD_SET_EFFECT,
    CMD_SET_COLOR,
    CMD_TUNNEL_CREATE,
    CMD_TUNNEL_CLOSE,
    CMD_SYNC_TUNNEL_MODE,

#ifdef CONFIG_DEVICE_STAGE
    CMD_SET_SYNC,
    CMD_SET_EQ_GAIN,
    CMD_SET_EQ_DECAY,
    CMD_SET_VU_GAIN,
    CMD_SET_VU_DECAY,
#elif defined(CONFIG_DEVICE_MOBILE)
    CMD_SET_DISPLAY_TEXT,
    CMD_READ_DISPLAY_FRAME,
    CMD_SYNC_MODE,
    CMD_SET_DISPLAY_TEXT_COLOR,
    CMD_SET_DISPLAY_COLOR,
    CMD_SET_BIND,
    CMD_SET_BIND_COLOR,
    CMD_SET_BIND_ENABLE,
#endif
} cmd_type_t;

/**
 * @brief Decoded command containing type and payload.
 */
typedef struct {
    cmd_type_t type;
    union {
        struct { uint8_t index; uint8_t value; } brightness;
        struct { uint8_t index; uint8_t value; } speed;
        struct { uint8_t index; uint8_t effect_id; } effect;
        struct { uint8_t index; uint8_t r; uint8_t g; uint8_t b; } color;
        struct { bool active; } tunnel;

        #ifdef CONFIG_DEVICE_STAGE
        struct { bool enable; } sync;
        struct { uint8_t data; } dsp_value;
        
        #elif defined(CONFIG_DEVICE_MOBILE)
        struct {
            uint8_t display_id;
            char text[MOBILE_DISPLAY_TEXT_MAX_LEN];
        } display_text;
        struct {
            uint8_t display_id;
        } read_display_frame;
        struct { bool active; } flag;
        struct { uint8_t index; uint8_t effect_id; } bind;
    #endif
    } data;
} received_cmd_t;

typedef void (*audio_cb_t)(const uint8_t *frame, size_t len);

esp_err_t protocol_router_process_tcp_frame(uint8_t *frame, size_t len);

esp_err_t protocol_router_process_espnow_frame(uint8_t *frame, size_t len);

esp_err_t protocol_router_init(audio_cb_t audio_cb);