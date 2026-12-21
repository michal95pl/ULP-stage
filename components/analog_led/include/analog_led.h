#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/uart.h"
#include "driver/gpio.h"

typedef struct {
    uart_port_t uart_num;
} analog_led_t;

esp_err_t analog_led_init(analog_led_t *led, uart_port_t uart_num, gpio_num_t tx_gpio);
esp_err_t analog_led_send_async(analog_led_t *led, uint8_t r, uint8_t g, uint8_t b);
bool analog_led_is_busy(analog_led_t *led);