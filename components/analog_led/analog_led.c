#include "analog_led.h"
#include <string.h>
#include <app_utils.h>

#define ANALOG_LED_RX_BUF_SIZE 256
#define BAUD_RATE 9600

esp_err_t analog_led_init(analog_led_t *led, uart_port_t uart_num, gpio_num_t tx_gpio)
{
    memset(led, 0, sizeof(analog_led_t));
    led->uart_num = uart_num;

    uart_config_t uart_config = {
        .baud_rate = BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    CHECK_ERR(uart_param_config(uart_num, &uart_config));
    CHECK_ERR(uart_set_pin(uart_num, tx_gpio, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    CHECK_ERR(uart_driver_install(uart_num, ANALOG_LED_RX_BUF_SIZE, 0, 0, NULL, 0));

    return ESP_OK;
}

esp_err_t analog_led_send_async(analog_led_t *led, uint8_t r, uint8_t g, uint8_t b)
{
    if (analog_led_is_busy(led)) {
        return ESP_ERR_INVALID_STATE;
    }

    const uint8_t data[3] = { r, g, b };
    int written = uart_tx_chars(led->uart_num, (const char *)data, sizeof(data));
    if (written != sizeof(data)) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

bool analog_led_is_busy(analog_led_t *led)
{
    return uart_wait_tx_done(led->uart_num, 0) != ESP_OK;
}