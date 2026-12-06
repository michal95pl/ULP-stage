#pragma once

#include "esp_err.h"
#include "protocol_router.h"
#include "espnow_manager.h"
#include "wifi_manager.h"

/**
 * @brief Initializes the application controller task
 *
 * @return
 *      - ESP_OK: Controller queue and FreeRTOS task created successfully.
 *      - ESP_ERR_NO_MEM: Failed to allocate memory for the event queue.
 *      - ESP_FAIL: Failed to create the controller FreeRTOS task.
 */
esp_err_t app_controller_init(void);

/**
 * @brief Posts a parsed appliction protocol command
 *
 * @param[in] cmd Pointer to the parsed command structure
 *
 * @return
 *      - ESP_OK: Command successfully queued.
 *      - ESP_ERR_INVALID_STATE: Controller has not been initialized.
 *      - ESP_ERR_INVALID_ARG: cmd pointer is NULL.
 *      - ESP_ERR_TIMEOUT: Event queue is full.
 */
esp_err_t app_controller_post_cmd(const received_cmd_t *cmd);

/**
 * @brief Posts an ESP-NOW link state transition
 *
 * @param[in] state New ESP-NOW connection state (e.g., ESPNOW_CONNECTED, ESPNOW_DISCONNECTED).
 *
 * @return
 *      - ESP_OK: Event successfully queued.
 *      - ESP_ERR_INVALID_STATE: Controller has not been initialized.
 *      - ESP_ERR_TIMEOUT: Event queue is full.
 */
esp_err_t app_controller_post_espnow_state(espnow_state_t state);

/**
 * @brief Posts a Wi-Fi state transition
 *
 * @param[in] state Wi-Fi client connection state (e.g., WIFI_APP_CONNECTED, WIFI_APP_DISCONNECTED).
 *
 * @return
 *      - ESP_OK: Event successfully queued.
 *      - ESP_ERR_INVALID_STATE: Controller has not been initialized.
 *      - ESP_ERR_TIMEOUT: Event queue is full.
 */
esp_err_t app_controller_post_wifi_state(wifi_state_t state);