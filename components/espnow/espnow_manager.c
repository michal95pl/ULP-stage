#include "espnow_manager.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>
#include "app_utils.h"
#include "freertos/semphr.h"

#define ESPNOW_QUEUE_SIZE       16
#define ESPNOW_MAX_PAYLOAD      250

#define ALIVE_INTERVAL_MS       3000
#define ALIVE_TIMEOUT_MS        5000
#define MAX_TX_FAILS            3

#define ESPNOW_HEADER_SIZE      6
#define ESPNOW_MAX_CHUNK_DATA   (ESPNOW_MAX_PAYLOAD - ESPNOW_HEADER_SIZE) // 244 B
#define ESPNOW_MAX_CHUNKS       15
#define ESPNOW_MAX_FRAME_SIZE   (ESPNOW_HEADER_SIZE + (ESPNOW_MAX_CHUNKS * ESPNOW_MAX_CHUNK_DATA)) // 3666 B

#ifdef CONFIG_DEVICE_STAGE
    static const uint8_t s_target_mac[ESP_NOW_ETH_ALEN] = {0xCC, 0x68, 0xC7, 0x81, 0x2A, 0x35};
#elif defined(CONFIG_DEVICE_MOBILE)
    static const uint8_t s_target_mac[ESP_NOW_ETH_ALEN] = {0xCC, 0x68, 0xC7, 0x81, 0x2B, 0x21};
#endif

static const uint8_t s_alive_frame[6] = {'A', 'L', 'V', 0x00, 0x00, 0x00};

static SemaphoreHandle_t s_tx_mutex = NULL;

static volatile int8_t s_last_rssi = -95;
static volatile int8_t s_last_noise_floor = -95;

typedef enum {
    EVT_RECV_DATA,
    EVT_SEND_DONE,
    EVT_ROLE_CHANGE
} espnow_evt_type_t;

typedef struct {
    espnow_evt_type_t type;
    union {
        struct {
            uint8_t buf[ESPNOW_MAX_PAYLOAD];
            int len;
        } rx;
        struct {
            esp_now_send_status_t status;
        } tx;
        bool new_is_host;
    } data;
} espnow_evt_t;



static espnow_state_t s_current_state = ESPNOW_DISCONNECTED;
static bool s_is_host = false;
static QueueHandle_t s_evt_queue = NULL;

static espnow_state_cb_t s_state_cb = NULL;
static espnow_data_cb_t s_data_cb = NULL;

static uint8_t s_rx_reasm_buf[ESPNOW_MAX_FRAME_SIZE];
static uint16_t s_rx_reasm_len = 0;
static uint8_t s_rx_expected_idx = 0;
static uint8_t s_rx_total_chunks = 0;
static bool s_rx_reasm_active = false;

static void reset_reasm(void)
{
    s_rx_reasm_active = false;
    s_rx_reasm_len = 0;
    s_rx_expected_idx = 0;
    s_rx_total_chunks = 0;
}

static void handle_rx_frame(const uint8_t *buf, uint16_t len)
{
    if (len < ESPNOW_HEADER_SIZE) {
        return;
    }

    if (memcmp(buf, "ALV", 3) == 0) {
        return;
    }

    uint8_t frag = buf[3];

    if (frag == 0x00) {
        s_data_cb(buf, len);
        return;
    }

    uint8_t chunk_idx = (frag >> 4) & 0x0F;
    uint8_t total_chunks = frag & 0x0F;

    if (total_chunks < 2 || chunk_idx >= total_chunks) {
        reset_reasm();
        return;
    }

    if (chunk_idx == 0) {
        memcpy(s_rx_reasm_buf, buf, len);
        s_rx_reasm_buf[3] = 0x00;
        s_rx_reasm_len = len;
        s_rx_expected_idx = 1;
        s_rx_total_chunks = total_chunks;
        s_rx_reasm_active = true;
    } else {
        if (!s_rx_reasm_active || chunk_idx != s_rx_expected_idx || total_chunks != s_rx_total_chunks || memcmp(s_rx_reasm_buf, buf, 3) != 0) {
            reset_reasm();
            return;
        }

        uint16_t chunk_data_len = len - ESPNOW_HEADER_SIZE;
        if ((s_rx_reasm_len + chunk_data_len) > ESPNOW_MAX_FRAME_SIZE) {
            reset_reasm();
            return;
        }

        memcpy(s_rx_reasm_buf + s_rx_reasm_len, buf + ESPNOW_HEADER_SIZE, chunk_data_len);
        s_rx_reasm_len += chunk_data_len;
        s_rx_expected_idx++;

        if (s_rx_expected_idx == s_rx_total_chunks) {
            uint16_t final_len = s_rx_reasm_len;
            reset_reasm();
            s_data_cb(s_rx_reasm_buf, final_len);
        }
    }
}

static void set_state(espnow_state_t new_state)
{
    if (s_current_state != new_state) {
        s_current_state = new_state;
        s_state_cb(new_state);
    }
}

static void espnow_recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (len <= 0 || len > ESPNOW_MAX_PAYLOAD || s_evt_queue == NULL) {
        return;
    }

    if (memcmp(info->src_addr, s_target_mac, ESP_NOW_ETH_ALEN) != 0) {
        return;
    }

    if (info->rx_ctrl != NULL) {
        s_last_rssi = (int8_t)info->rx_ctrl->rssi;
        s_last_noise_floor = (int8_t)info->rx_ctrl->noise_floor;
    }

    espnow_evt_t evt = {
        .type = EVT_RECV_DATA,
        .data.rx.len = len
    };
    memcpy(evt.data.rx.buf, data, len);

    xQueueSend(s_evt_queue, &evt, 0);
}

static void espnow_send_cb(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    if (s_evt_queue == NULL) {
        return;
    }

    espnow_evt_t evt = {
        .type = EVT_SEND_DONE,
        .data.tx.status = status
    };
    xQueueSend(s_evt_queue, &evt, 0);
}

static void espnow_task(void *pvParameters)
{
    espnow_evt_t evt;
    uint8_t tx_fail_count = 0;

    TickType_t last_alive_tx_tick = xTaskGetTickCount();
    TickType_t last_rx_tick = xTaskGetTickCount();

    while (1) {
        BaseType_t got_evt = xQueueReceive(s_evt_queue, &evt, pdMS_TO_TICKS(500));
        TickType_t now = xTaskGetTickCount();

        if (got_evt == pdTRUE && evt.type == EVT_ROLE_CHANGE) {
            if (s_is_host == evt.data.new_is_host) {
                continue;
            }
            s_is_host = evt.data.new_is_host;
            tx_fail_count = 0;
            last_rx_tick = now;

            if (s_is_host) {
                espnow_manager_send(s_alive_frame, sizeof(s_alive_frame));
                last_alive_tx_tick = now;
            }
            continue;
        }

        if (s_is_host) {
            if (got_evt == pdTRUE) {
                if (evt.type == EVT_SEND_DONE) {
                    if (evt.data.tx.status == ESP_NOW_SEND_SUCCESS) {
                        tx_fail_count = 0;
                        last_alive_tx_tick = now;
                        set_state(ESPNOW_CONNECTED);
                    } else {
                        tx_fail_count++;
                        if (tx_fail_count >= MAX_TX_FAILS) {
                            set_state(ESPNOW_DISCONNECTED);
                        }
                    }
                } else if (evt.type == EVT_RECV_DATA) {
                    tx_fail_count = 0;
                    set_state(ESPNOW_CONNECTED);
                    handle_rx_frame(evt.data.rx.buf, evt.data.rx.len);
                }
            }

            // send alive command
            if ((now - last_alive_tx_tick) >= pdMS_TO_TICKS(ALIVE_INTERVAL_MS)) {
                espnow_manager_send(s_alive_frame, sizeof(s_alive_frame));
                last_alive_tx_tick = now;
            }
        }
        else {
            if (got_evt == pdTRUE && evt.type == EVT_RECV_DATA) {
                last_rx_tick = now;
                set_state(ESPNOW_CONNECTED);

                if (evt.data.rx.len >= 6 && memcmp(evt.data.rx.buf, "ALV", 3) != 0) {
                    handle_rx_frame(evt.data.rx.buf, evt.data.rx.len);
                }
            }

            if ((now - last_rx_tick) >= pdMS_TO_TICKS(ALIVE_TIMEOUT_MS)) {
                set_state(ESPNOW_DISCONNECTED);
            }
        }
    }
}

esp_err_t espnow_manager_init(espnow_state_cb_t state_cb, espnow_data_cb_t data_cb)
{
    if (state_cb == NULL || data_cb == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_state_cb = state_cb;
    s_data_cb = data_cb;

    s_tx_mutex = xSemaphoreCreateMutex();

    s_evt_queue = xQueueCreate(16, sizeof(espnow_evt_t));
    if (!s_evt_queue) return ESP_ERR_NO_MEM;

    CHECK_ERR(esp_now_init());
    CHECK_ERR(esp_now_register_recv_cb(espnow_recv_cb));
    CHECK_ERR(esp_now_register_send_cb(espnow_send_cb));

    esp_now_peer_info_t peer = {
        .channel = 0,
        .ifidx = WIFI_IF_AP,
        .encrypt = false,
    };
    memcpy(peer.peer_addr, s_target_mac, ESP_NOW_ETH_ALEN);
    CHECK_ERR(esp_now_add_peer(&peer));

    if (xTaskCreate(espnow_task, "espnow_task", 4096, NULL, 4, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    
    return ESP_OK;
}

void espnow_manager_set_host(bool is_host)
{
    if (s_evt_queue == NULL) {
        return;
    }

    espnow_evt_t evt = {
        .type = EVT_ROLE_CHANGE,
        .data.new_is_host = is_host
    };
    xQueueSend(s_evt_queue, &evt, pdMS_TO_TICKS(100));
}

esp_err_t espnow_manager_send(const uint8_t *frame, uint16_t frame_len)
{
    if (frame == NULL || frame_len < ESPNOW_HEADER_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }

    if (xSemaphoreTake(s_tx_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t err = ESP_OK;

    if (frame_len <= ESPNOW_MAX_PAYLOAD) {
        err = esp_now_send(s_target_mac, frame, frame_len);
        xSemaphoreGive(s_tx_mutex);
        return err;
    }

    uint16_t payload_len = frame_len - ESPNOW_HEADER_SIZE;
    uint8_t total_chunks = (uint8_t)((payload_len + ESPNOW_MAX_CHUNK_DATA - 1) / ESPNOW_MAX_CHUNK_DATA);

    if (total_chunks > ESPNOW_MAX_CHUNKS) {
        xSemaphoreGive(s_tx_mutex);
        return ESP_ERR_INVALID_SIZE;
    }
    

    uint8_t chunk_buf[ESPNOW_MAX_PAYLOAD];
    uint16_t offset = 0;

    for (uint8_t i = 0; i < total_chunks; i++) {
        uint16_t remaining = payload_len - offset;
        uint16_t chunk_data_len = (remaining > ESPNOW_MAX_CHUNK_DATA) ? ESPNOW_MAX_CHUNK_DATA : remaining;

        memcpy(chunk_buf, frame, ESPNOW_HEADER_SIZE);
        chunk_buf[3] = (uint8_t)(((i & 0x0F) << 4) | (total_chunks & 0x0F));
        memcpy(chunk_buf + ESPNOW_HEADER_SIZE, frame + ESPNOW_HEADER_SIZE + offset, chunk_data_len);

        err = esp_now_send(s_target_mac, chunk_buf, ESPNOW_HEADER_SIZE + chunk_data_len);
        if (err != ESP_OK) {
            break;
        }

        offset += chunk_data_len;

        if (i + 1 < total_chunks) {
            vTaskDelay(pdMS_TO_TICKS(3));
        }
    }

    xSemaphoreGive(s_tx_mutex);
    return err;
}

esp_err_t espnow_manager_send_fast(const uint8_t *frame, uint16_t frame_len)
{
    if (xSemaphoreTake(s_tx_mutex, 0) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t err = esp_now_send(s_target_mac, frame, frame_len);
    xSemaphoreGive(s_tx_mutex);
    return err;
}

bool espnow_manager_is_connected(void)
{
    return (s_current_state == ESPNOW_CONNECTED);
}

void espnow_manager_get_radio_stats(int8_t *rssi, int8_t *noise_floor)
{
    if (rssi != NULL) {
        *rssi = s_last_rssi;
    }
    if (noise_floor != NULL) {
        *noise_floor = s_last_noise_floor;
    }
}