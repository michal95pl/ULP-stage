#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

void gui_manager_init(void);
void gui_set_wifi_connected(bool connected);
void gui_update_wifi_radio(int8_t rssi, int8_t noise_floor);
void gui_set_espnow_connected(bool connected);
void gui_update_espnow_radio(int8_t rssi, int8_t noise_floor);
void gui_set_tunnel_state(uint8_t state);
void gui_set_sync_active(bool active);

#if !defined(CONFIG_DEVICE_MOBILE)
void gui_update_dbu(float dbu_l, float dbu_r);
#endif