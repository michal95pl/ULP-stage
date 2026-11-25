#pragma once

#include "esp_err.h"
#include "protocol_router.h"

esp_err_t app_controller_post_cmd(const received_cmd_t *cmd);
esp_err_t app_controller_init(void);