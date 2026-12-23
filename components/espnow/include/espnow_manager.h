#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    ESPNOW_DISCONNECTED = 0,
    ESPNOW_CONNECTED
} espnow_state_t;

typedef void (*espnow_state_cb_t)(espnow_state_t state);
typedef void (*espnow_data_cb_t)(const uint8_t *data, uint16_t len);

esp_err_t espnow_manager_init(espnow_state_cb_t state_cb, espnow_data_cb_t data_cb);

esp_err_t espnow_manager_send(const uint8_t *frame, uint16_t frame_len);

esp_err_t espnow_manager_send_fast(const uint8_t *frame, uint16_t frame_len);

void espnow_manager_set_host(bool is_host);

bool espnow_manager_is_connected(void);

void espnow_manager_get_radio_stats(int8_t *rssi, int8_t *noise_floor);