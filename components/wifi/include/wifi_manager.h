#pragma once

#include "esp_err.h"
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    WIFI_APP_CONNECTED,
    WIFI_APP_DISCONNECTED,
} wifi_state_t;

typedef void (*wifi_state_cb_t)(wifi_state_t status);
typedef void (*wifi_data_cb_t)(uint8_t buffer[], uint16_t length);

/**
 * @brief Initializes the Wi-Fi interface and starts the TCP server
 *
 * @param[in] wifi_state_callback    Callback invoked on connection state changes.
 * @param[in] wifi_data_rcv_callback Callback invoked when data frame is received.
 *
 * @return
 *      - ESP_OK: Initialization succeeded.
 *      - ESP_FAIL / other esp_err_t codes: Network stack or Wi-Fi initialization error.
 */
esp_err_t wifi_init(wifi_state_cb_t wifi_state_callback, wifi_data_cb_t wifi_data_rcv_callback);


/**
 * @brief Builds a protocol frame and sends it to the currently connected TCP client.
 *
 * This function is thread-safe.
 * @param[in] cmd         3-character command code (e.g., "ACK", "DAT")
 * @param[in] payload     Pointer to the payload data to send (may be NULL if payload_len == 0).
 * @param[in] payload_len Length of the payload in bytes.
 *
 * @return
 *      - ESP_OK: The entire frame was successfully queued for transmission.
 *      - ESP_ERR_INVALID_STATE: No TCP client is currently connected or the module is not initialized.
 *      - ESP_ERR_INVALID_SIZE: Total frame size (header + payload) exceeds the TX buffer capacity.
 *      - ESP_ERR_TIMEOUT: Timed out waiting to acquire the transmission mutex.
 *      - ESP_FAIL: Socket send error (e.g., peer closed the connection during transmission).
 */
esp_err_t wifi_tcp_send(const char cmd[3], const uint8_t *payload, uint16_t payload_len);


/**
 * @brief Enables or disables TCP client connections.
 *
 * When enabled is set to false, any currently connected TCP client is immediately
 * disconnected and new incoming connection attempts are rejected.
 * This function is thread-safe.
 *
 * @param[in] enabled True to allow incoming TCP connections,
 *                    false to disconnect the active client and reject new connections.
 */
void wifi_tcp_set_connections_enabled(bool enabled);