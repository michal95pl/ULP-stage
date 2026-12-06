#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "espnow_manager.h"
#include "wifi_manager.h"

#define APP_ESPNOW_CONNECT_TIMEOUT_MS 5000

esp_err_t app_tunnel_send_response(const char cmd[3], const uint8_t *payload, uint16_t payload_len);

esp_err_t app_tunnel_create(void);
esp_err_t app_tunnel_close(void);
void app_tunnel_set_tunneling_mode(bool active);

void app_tunnel_on_espnow_state(espnow_state_t state);
void app_tunnel_on_wifi_disconnected(void);
void app_tunnel_check_timeout(TickType_t now);

bool app_tunnel_needs_espnow_host(void);
bool app_tunnel_is_connecting(void);
int app_tunnel_get_state(void);