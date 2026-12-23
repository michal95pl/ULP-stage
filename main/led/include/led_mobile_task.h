#pragma once

#include "esp_err.h"


esp_err_t led_mobile_task_start(void);

void led_mobile_task_update_audio(const uint8_t *payload, size_t len);