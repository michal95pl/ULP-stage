#pragma once

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "driver/gpio.h"

typedef void (*i2s_rx_callback_t)(const int32_t *left, const int32_t *right, size_t count);


esp_err_t pcm1808_init(i2s_rx_callback_t cb);