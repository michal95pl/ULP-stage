#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "protocol_router.h"
#include "espnow_manager.h"

const char *app_device_get_who_payload(void);
esp_err_t   app_device_handle_read_status(void);
esp_err_t   app_device_handle_cmd(const received_cmd_t *cmd);

void app_device_on_espnow_state(espnow_state_t state);
void app_device_check_timeout(TickType_t now);
bool app_device_needs_espnow_host(void);
bool app_device_is_connecting(void);