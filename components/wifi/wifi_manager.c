#include "wifi_manager.h"

#include "sdkconfig.h"

#include <app_utils.h>

#include "esp_wifi.h"
#include "esp_netif.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include <lwip/netdb.h>

#include "freertos/FreeRTOS.h"
#include <freertos/task.h>
#include "freertos/semphr.h"

#include "esp_system.h"
#include "esp_event.h"
#include <arpa/inet.h>
#include <sys/time.h>
#include <string.h>
#include <sys/param.h>

#define WIFI_AP_SSID CONFIG_WIFI_AP_SSID
#define WIFI_AP_PASS CONFIG_WIFI_AP_PASS

#define WIFI_AP_CHANNEL 1
#define TCP_SERVER_PORT 1234

#define HEADER_SIZE 6
#define RX_BUFFER_SIZE    1024
#define TX_BUFFER_SIZE    1024

static TaskHandle_t s_tcp_server_task_handle = NULL;
static SemaphoreHandle_t s_tx_mutex = NULL;

static wifi_state_cb_t s_app_callback = NULL;
static wifi_data_cb_t s_data_callback = NULL;

static int s_client_sock = -1;
static bool s_enabled_connections = true;

static uint8_t rx_buffer[RX_BUFFER_SIZE];
static uint8_t tx_buffer[TX_BUFFER_SIZE];

static void tcp_server_task(void *pvParameters);

static void internal_wifi_event_handler(void* arg, esp_event_base_t event_base,
                                        int32_t event_id, void* event_data)
{
    if (event_base != WIFI_EVENT) {
        return;
    }

    if (event_id == WIFI_EVENT_AP_START) {
        if (s_tcp_server_task_handle == NULL) {
            xTaskCreate(
                tcp_server_task,
                "tcp_server",
                4096,
                NULL,
                5,
                &s_tcp_server_task_handle
            );
        }
    }
}

esp_err_t wifi_init(wifi_state_cb_t wifi_state_callback, wifi_data_cb_t wifi_data_rcv_callback)
{
    s_app_callback = wifi_state_callback;
    s_data_callback = wifi_data_rcv_callback;

    s_tx_mutex = xSemaphoreCreateMutex();

    CHECK_ERR(esp_netif_init());
    
    if (esp_netif_create_default_wifi_ap() == NULL) return ESP_FAIL;

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    CHECK_ERR(esp_wifi_init(&cfg));

    CHECK_ERR(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, 
                                                  &internal_wifi_event_handler, NULL, NULL));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = WIFI_AP_SSID,
            .ssid_len = sizeof(WIFI_AP_SSID) - 1,
            .channel = WIFI_AP_CHANNEL,
            .password = WIFI_AP_PASS,
            .max_connection = 4,
            .authmode = (sizeof(WIFI_AP_PASS) > 1) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN,
        },
    };

    CHECK_ERR(esp_wifi_set_mode(WIFI_MODE_AP));
    CHECK_ERR(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));

    CHECK_ERR(esp_wifi_start());

    return ESP_OK;
}


static bool recv_exact_timeout(int sock, uint8_t *buf, size_t target_len, int32_t timeout_ms)
{
    size_t total_received = 0;

    while (total_received < target_len) {
        if (timeout_ms >= 0) {
            fd_set read_fds;
            FD_ZERO(&read_fds);
            FD_SET(sock, &read_fds);

            struct timeval tv;
            tv.tv_sec = timeout_ms / 1000;
            tv.tv_usec = (timeout_ms % 1000) * 1000;

            int sel = select(sock + 1, &read_fds, NULL, NULL, &tv);
            if (sel <= 0) {
                return false;
            }
        }

        int r = recv(sock, buf + total_received, target_len - total_received, 0);
        if (r <= 0) {
            return false;
        }
        total_received += r;
    }
    return true;
}

static bool recv_exact(int sock, uint8_t *buf, size_t target_len)
{
    return recv_exact_timeout(sock, buf, target_len, -1);
}

static void close_client_session(void)
{
    int sock_to_close = -1;

    if (xSemaphoreTake(s_tx_mutex, portMAX_DELAY) == pdTRUE) {
        sock_to_close = s_client_sock;
        s_client_sock = -1;
        xSemaphoreGive(s_tx_mutex);
    }

    if (sock_to_close >= 0) {
        shutdown(sock_to_close, SHUT_RDWR);
        close(sock_to_close);
        if (s_app_callback) {
            s_app_callback(WIFI_APP_DISCONNECTED);
        }
    }
}

void wifi_tcp_set_connections_enabled(bool enabled)
{
    int sock_to_shutdown = -1;

    if (xSemaphoreTake(s_tx_mutex, portMAX_DELAY) == pdTRUE) {
        s_enabled_connections = enabled;
        if (!enabled && s_client_sock >= 0) {
            sock_to_shutdown = s_client_sock;
        }
        xSemaphoreGive(s_tx_mutex);
    }

    if (sock_to_shutdown >= 0) {
        shutdown(sock_to_shutdown, SHUT_RDWR);
    }
}

static void enable_tcp_keepalive(int sock)
{
    int keepalive = 1;
    int keepidle = 5;
    int keepintvl = 2;
    int keepcnt = 3;

    setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPIDLE, &keepidle, sizeof(keepidle));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
    setsockopt(sock, IPPROTO_TCP, TCP_KEEPCNT, &keepcnt, sizeof(keepcnt));
}

static void tcp_server_task(void *pvParameters)
{
    struct sockaddr_in dest_addr = {
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_family = AF_INET,
        .sin_port = htons(TCP_SERVER_PORT),
    };

    int listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (listen_sock < 0) {
        s_tcp_server_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }

    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));


    if (bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr)) != 0 || listen(listen_sock, 1) != 0) {
        close(listen_sock);
        s_tcp_server_task_handle = NULL;
        vTaskDelete(NULL);
        return;
    }

    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(listen_sock, &read_fds);
        int max_fd = listen_sock;

        if (s_client_sock >= 0) {
            FD_SET(s_client_sock, &read_fds);
            if (s_client_sock > max_fd) {
                max_fd = s_client_sock;
            }
        }

        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
            continue;
        }

        // client connecting
        if (FD_ISSET(listen_sock, &read_fds)) {
            struct sockaddr_in source_addr;
            socklen_t addr_len = sizeof(source_addr);
            int new_sock = accept(listen_sock, (struct sockaddr *)&source_addr, &addr_len);

            if (new_sock >= 0) {
                bool reject = false;

                xSemaphoreTake(s_tx_mutex, portMAX_DELAY);
                if (s_client_sock >= 0 || !s_enabled_connections) {
                    reject = true;
                } else {
                    s_client_sock = new_sock;
                }
                xSemaphoreGive(s_tx_mutex);

                if (reject) {
                    close(new_sock);
                } else {
                    enable_tcp_keepalive(new_sock);
                    if (s_app_callback) {
                        s_app_callback(WIFI_APP_CONNECTED);
                    }
                }
            }
        }

        if (s_client_sock >= 0 && FD_ISSET(s_client_sock, &read_fds)) {
            if (!recv_exact(s_client_sock, rx_buffer, HEADER_SIZE)) {
                close_client_session();
                continue;
            }

            uint16_t net_len;
            memcpy(&net_len, &rx_buffer[4], sizeof(uint16_t));
            uint16_t payload_len = ntohs(net_len);
            
            size_t total_frame_len = HEADER_SIZE + payload_len;
            if (total_frame_len > sizeof(rx_buffer)) {
                close_client_session();
                continue;
            }

            if (payload_len > 0) {
                if (!recv_exact_timeout(s_client_sock, rx_buffer + HEADER_SIZE, payload_len, 5000)) {
                    close_client_session();
                    continue;
                }
            }

            if (s_data_callback) {
                s_data_callback(rx_buffer, total_frame_len);
            }

            wifi_tcp_send("WAC", NULL, 0);
        }
    }
}

static bool send_exact(int sock, const uint8_t *buf, size_t len)
{
    size_t total_sent = 0;
    while (total_sent < len) {
        int sent = send(sock, buf + total_sent, len - total_sent, 0);
        if (sent <= 0) {
            return false;
        }
        total_sent += sent;
    }
    return true;
}

esp_err_t wifi_tcp_send(const char cmd[3], const uint8_t *payload, uint16_t payload_len)
{
    if (s_tx_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    size_t total_len = HEADER_SIZE + payload_len;
    if (total_len > TX_BUFFER_SIZE) {
        return ESP_ERR_INVALID_SIZE;
    }

    if (xSemaphoreTake(s_tx_mutex, pdMS_TO_TICKS(1000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    esp_err_t result = ESP_OK;

    int sock = s_client_sock;
    if (sock < 0) {
        result = ESP_ERR_INVALID_STATE;
        goto cleanup;
    }

    tx_buffer[0] = (uint8_t)cmd[0];
    tx_buffer[1] = (uint8_t)cmd[1];
    tx_buffer[2] = (uint8_t)cmd[2];
    tx_buffer[3] = 0x00; // Reserved

    uint16_t net_len = htons(payload_len);
    memcpy(&tx_buffer[4], &net_len, sizeof(uint16_t));

    if (payload != NULL && payload_len > 0) {
        memcpy(&tx_buffer[HEADER_SIZE], payload, payload_len);
    }

    if (!send_exact(sock, tx_buffer, total_len)) {
        result = ESP_FAIL;
    }

cleanup:
    xSemaphoreGive(s_tx_mutex);
    return result;
}