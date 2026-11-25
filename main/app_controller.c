#include "app_controller.h"

#include "stage_state.h"
#include "wifi_manager.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#define APP_QUEUE_LEN       16
#define STATUS_JSON_BUF_LEN 1024

typedef enum {
    APP_EVT_CMD,
    APP_EVT_TUNNEL_STATE,
    APP_EVT_WIFI_STATE,
    APP_EVT_SYNC_STATE
} app_event_type_t;

typedef struct {
    app_event_type_t type;
    union {
        received_cmd_t cmd;
    } payload;
} app_event_t;

typedef enum {
    WIFI_CLIENT_DISCONNECTED,
    WIFI_CLIENT_CONNECTED
} wifi_fsm_t;

typedef enum {
    TUNNEL_CLOSED,
    TUNNEL_PROXYING,
    TUNNEL_TUNNELING
} tunnel_fsm_t;

typedef enum {
    SYNC_DISACTIVE,
    SYNC_ACTIVE
} sync_fsm_t;

typedef struct {
    wifi_fsm_t   wifi;
    tunnel_fsm_t tunnel;
    sync_fsm_t   sync;
} app_context_t;

static app_context_t s_ctx = {
    .wifi   = WIFI_CLIENT_DISCONNECTED,
    .tunnel = TUNNEL_CLOSED,
    .sync   = SYNC_DISACTIVE,
};

static QueueHandle_t s_event_queue = NULL;
static char s_status_json_buf[STATUS_JSON_BUF_LEN];

static stage_led_strip_t *get_strip_by_index(uint8_t index)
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

static esp_err_t handle_read_status(void)
{
    int json_len = stage_state_encode_json(s_status_json_buf, sizeof(s_status_json_buf));
    if (json_len < 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    return wifi_tcp_send("WST", (const uint8_t *)s_status_json_buf, (uint16_t)json_len);
}

static esp_err_t handle_set_sync(bool enable)
{
    esp_err_t err = ESP_OK;

    if (enable) {
        // TODO: logic
        enable = false;
    } else {
        // TODO: logic
        enable = false;
    }

    if (err != ESP_OK) {
        return err;
    }

    stage_state_t *st = stage_state_get();
    if (st != NULL) {
        st->synch = enable;
    }
    s_ctx.sync = enable ? SYNC_ACTIVE : SYNC_DISACTIVE;

    uint8_t resp = enable ? 0x01 : 0x00;
    return wifi_tcp_send("WSS", &resp, sizeof(resp));
}

static esp_err_t handle_protocol_cmd(const received_cmd_t *cmd)
{
    if (cmd == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    stage_led_strip_t *strip = NULL;
    switch (cmd->type) {
        case CMD_READ_STATUS:
            return handle_read_status();

        case CMD_SET_SYNC:
            return handle_set_sync(cmd->data.sync.enable);

        case CMD_SET_BRIGHTNESS:
            strip = get_strip_by_index(cmd->data.brightness.index);
            if (strip == NULL) {
                return ESP_ERR_INVALID_ARG;
            }
            strip->brightness = cmd->data.brightness.value;
            return ESP_OK;

        case CMD_SET_SPEED:
            strip = get_strip_by_index(cmd->data.speed.index);
            if (strip == NULL) {
                return ESP_ERR_INVALID_ARG;
            }
            strip->speed_effect = cmd->data.speed.value;
            return ESP_OK;

        case CMD_SET_EFFECT:
            strip = get_strip_by_index(cmd->data.effect.index);
            if (strip == NULL) {
                return ESP_ERR_INVALID_ARG;
            }
            strip->effect = cmd->data.effect.effect_id;
            return ESP_OK;

        case CMD_SET_COLOR:
            strip = get_strip_by_index(cmd->data.color.index);
            if (strip == NULL) {
                return ESP_ERR_INVALID_ARG;
            }
            strip->color1.r = cmd->data.color.r;
            strip->color1.g = cmd->data.color.g;
            strip->color1.b = cmd->data.color.b;
            return ESP_OK;

        case CMD_TUNNEL_CREATE:
        case CMD_TUNNEL_CLOSE:
            return ESP_ERR_NOT_SUPPORTED;

        default:
            return ESP_ERR_INVALID_ARG;
    }
}

static void app_controller_task(void *pvParameters)
{
    app_event_t evt;
    while (1) {
        if (xQueueReceive(s_event_queue, &evt, portMAX_DELAY) == pdTRUE) {
            switch (evt.type) {
                case APP_EVT_CMD:
                    handle_protocol_cmd(&evt.payload.cmd);
                    break;
                case APP_EVT_TUNNEL_STATE:
                    break;
                case APP_EVT_WIFI_STATE:
                    break;
                case APP_EVT_SYNC_STATE:
                    break;
                default:
                    break;
            }
        }
    }
}

esp_err_t app_controller_init(void)
{
    s_event_queue = xQueueCreate(APP_QUEUE_LEN, sizeof(app_event_t));
    if (s_event_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    BaseType_t ok = xTaskCreate(
        app_controller_task,
        "app_ctrl",
        4096,
        NULL,
        4,
        NULL
    );

    return (ok == pdPASS) ? ESP_OK : ESP_FAIL;
}

esp_err_t app_controller_post_cmd(const received_cmd_t *cmd)
{
    if (s_event_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (cmd == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    app_event_t evt = {
        .type = APP_EVT_CMD,
        .payload.cmd = *cmd,
    };

    if (xQueueSend(s_event_queue, &evt, 0) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}