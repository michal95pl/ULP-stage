#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "oled_display.h"
#include "splash_animation_data.h"
#include "esp_wifi.h"
#include "espnow_manager.h"
#include "gui_manager.h"

#define DBU_MIN -60.0f
#define DBU_MAX 0.0f
#define GUI_FRAME_MS 50 // 20 FPS
#define CARD_ROTATE_TICKS 100 // 100 * 50 ms = 4 s
#define SPLASH_FRAME_MS 50 // ~16 FPS
#define SPLASH_HOLD_MS 1000
#define RADIO_POLL_TICKS 20

#if defined(CONFIG_DEVICE_MOBILE)
    #define CARD_LINE1_PAGE 1
    #define CARD_LINE2_PAGE 2
#else
    #define CARD_LINE1_PAGE 0
    #define CARD_LINE2_PAGE 1
#endif

typedef struct {
    bool     connected;
    int8_t   rssi;
    int8_t   noise_floor;
} link_telemetry_t;

typedef struct {
    uint8_t  tunnel_state;   // 0=OFF, 1=PRX, 2=TUN
    bool     sync_active;
} sys_status_t;

typedef enum {
    TOP_CARD_STATUS = 0,
    TOP_CARD_ESPNOW,
    TOP_CARD_WIFI,
    TOP_CARD_COUNT
} top_card_t;

static volatile link_telemetry_t s_espnow_tel = {.noise_floor = -95};
static volatile link_telemetry_t s_wifi_tel = {.noise_floor = -95};
static volatile sys_status_t s_sys = {0};

#if defined(CONFIG_DEVICE_STAGE)
static volatile float s_latest_dbu_l = DBU_MIN;
static volatile float s_latest_dbu_r = DBU_MIN;
static float s_peak_hold_l = DBU_MIN;
static float s_peak_hold_r = DBU_MIN;
#endif

static const char *tunnel_short_str(uint8_t st)
{
    switch (st) {
        case 1:  return "PRX";
        case 2:  return "TUN";
        default: return "---";
    }
}

static bool is_card_visible(top_card_t card)
{
    switch (card) {
        case TOP_CARD_STATUS:
            return true;
        case TOP_CARD_ESPNOW:
            return s_espnow_tel.connected;
        case TOP_CARD_WIFI:
            return s_wifi_tel.connected;
        default:
            return false;
    }
}

static top_card_t next_visible_card(top_card_t current)
{
    for (uint8_t i = 1; i <= TOP_CARD_COUNT; i++) {
        top_card_t candidate = (top_card_t)((current + i) % TOP_CARD_COUNT);
        if (is_card_visible(candidate)) {
            return candidate;
        }
    }
    return TOP_CARD_STATUS;
}

static void draw_top_bar(top_card_t card)
{
    char line1[24];
    char line2[24];

    uint8_t visible_count = 0;
    for (uint8_t i = 0; i < TOP_CARD_COUNT; i++) {
        if (is_card_visible((top_card_t)i)) {
            visible_count++;
        }
    }

    uint8_t start_x = 128 - (visible_count * 6);
    uint8_t dot_idx = 0;
    for (uint8_t i = 0; i < TOP_CARD_COUNT; i++) {
        if (!is_card_visible((top_card_t)i)) {
            continue;
        }
        uint8_t cx = start_x + (dot_idx * 6);
        if (i == card) {
            oled_fill_rect(cx, 1, 3, 3, true);
        } else {
            oled_draw_pixel(cx + 1, 2, true);
        }
        dot_idx++;
    }

    switch (card) {
        case TOP_CARD_STATUS:
            snprintf(line1, sizeof(line1), "WF:%s TN:%s",
                     s_wifi_tel.connected ? "OK" : "--",
                     tunnel_short_str(s_sys.tunnel_state));
            snprintf(line2, sizeof(line2), "SYNC: %s",
                     s_sys.sync_active ? "ACTIVE" : "OFF");
            oled_draw_text(0, CARD_LINE1_PAGE, line1);
            oled_draw_text(0, CARD_LINE2_PAGE, line2);
            break;

        case TOP_CARD_ESPNOW: {
            int16_t snr = s_espnow_tel.connected
                          ? ((int16_t)s_espnow_tel.rssi - (int16_t)s_espnow_tel.noise_floor)
                          : 0;
            snprintf(line1, sizeof(line1), "NOW SNR:%ddB", snr);
            snprintf(line2, sizeof(line2), "NF:%d", s_espnow_tel.noise_floor);
            oled_draw_text(0, CARD_LINE1_PAGE, line1);
            oled_draw_text(0, CARD_LINE2_PAGE, line2);
            break;
        }

        case TOP_CARD_WIFI: {
            int16_t snr = s_wifi_tel.connected
                          ? ((int16_t)s_wifi_tel.rssi - (int16_t)s_wifi_tel.noise_floor)
                          : 0;
            snprintf(line1, sizeof(line1), "WIFI SNR:%ddB", snr);
            snprintf(line2, sizeof(line2), "NF:%d", s_wifi_tel.noise_floor);
            oled_draw_text(0, CARD_LINE1_PAGE, line1);
            oled_draw_text(0, CARD_LINE2_PAGE, line2);
            break;
        }

        default:
            break;
    }

#if defined(CONFIG_DEVICE_STAGE)
    oled_fill_rect(0, 18, 128, 1, true);
#endif
}

#if defined(CONFIG_DEVICE_STAGE)

static uint8_t dbu_to_width(float dbu, uint8_t max_w)
{
    if (dbu <= DBU_MIN) return 0;
    if (dbu >= DBU_MAX) return max_w;
    float norm = (dbu - DBU_MIN) / (DBU_MAX - DBU_MIN);
    return (uint8_t)(norm * max_w);
}

static void draw_single_bar(uint8_t x, uint8_t y, uint8_t w, uint8_t h, float dbu, float *peak_hold)
{
    if (dbu >= *peak_hold) {
        *peak_hold = dbu;
    } else {
        *peak_hold -= 0.75f;
        if (*peak_hold < DBU_MIN) *peak_hold = DBU_MIN;
    }

    oled_draw_rect(x, y, w, h, true);

    uint8_t inner_max = w - 4;
    uint8_t fill_w = dbu_to_width(dbu, inner_max);
    uint8_t peak_x = dbu_to_width(*peak_hold, inner_max);

    if (fill_w > 0) {
        oled_fill_rect(x + 2, y + 2, fill_w, h - 4, true);
    }

    if (peak_x > 1) {
        oled_fill_rect(x + 2 + peak_x - 1, y + 1, 2, h - 2, true);
    }
}

static void draw_dbu_meters(float dbu_l, float dbu_r)
{
    oled_draw_text(0, 4, "L");
    draw_single_bar(12, 30, 116, 12, dbu_l, &s_peak_hold_l);

    oled_draw_text(0, 6, "R");
    draw_single_bar(12, 46, 116, 12, dbu_r, &s_peak_hold_r);

    const float ticks[] = { -40.0f, -20.0f, -6.0f, 0.0f };
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t tx = 14 + dbu_to_width(ticks[i], 112);
        oled_fill_rect(tx, 60, 1, 3, true);
    }
}
#endif

static void play_splash_animation(void)
{
#if defined(CONFIG_DEVICE_STAGE)
    const size_t frame_count = sizeof(stage_splash_screen_anim) / sizeof(stage_splash_screen_anim[0]);
#else
    const size_t frame_count = sizeof(mobile_splash_screen_anim) / sizeof(mobile_splash_screen_anim[0]);
#endif

    for (size_t i = 0; i < frame_count; i++) {
#if defined(CONFIG_DEVICE_STAGE)
        oled_draw_bitmap(stage_splash_screen_anim[i]);
#else
        oled_draw_bitmap(mobile_splash_screen_anim[i]);
#endif
        oled_flush();
        vTaskDelay(pdMS_TO_TICKS(SPLASH_FRAME_MS));
    }

    vTaskDelay(pdMS_TO_TICKS(SPLASH_HOLD_MS));
}

static void refresh_radio_telemetry(void)
{
    int8_t en_rssi = -95;
    int8_t en_nf = -95;
    espnow_manager_get_radio_stats(&en_rssi, &en_nf);
    s_espnow_tel.rssi = en_rssi;
    s_espnow_tel.noise_floor = en_nf;

    if (s_wifi_tel.connected) {
        wifi_sta_list_t sta_list;
        if (esp_wifi_ap_get_sta_list(&sta_list) == ESP_OK && sta_list.num > 0) {
            s_wifi_tel.rssi = (int8_t)sta_list.sta[0].rssi;
            s_wifi_tel.noise_floor = -95;
        }
    }
}

static void gui_task(void *pvParameters)
{
    play_splash_animation();

    top_card_t active_card = TOP_CARD_STATUS;
    uint16_t card_ticks = 0;
    uint8_t radio_poll_ticks = RADIO_POLL_TICKS;
    TickType_t last_wake_time = xTaskGetTickCount();

    while (1) {
        if (++radio_poll_ticks >= RADIO_POLL_TICKS) {
            radio_poll_ticks = 0;
            refresh_radio_telemetry();
        }

        if (!is_card_visible(active_card)) {
            active_card = next_visible_card(active_card);
            card_ticks = 0;
        } else if (++card_ticks >= CARD_ROTATE_TICKS) {
            card_ticks = 0;
            active_card = next_visible_card(active_card);
        }

        oled_clear();
        draw_top_bar(active_card);
#if defined(CONFIG_DEVICE_STAGE)
        draw_dbu_meters(s_latest_dbu_l, s_latest_dbu_r);
#endif
        oled_flush();

        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(GUI_FRAME_MS));
    }
}

void gui_manager_init(void)
{
    xTaskCreatePinnedToCore(gui_task, "gui_task", 4096, NULL, 2, NULL, 1);
}

#if defined(CONFIG_DEVICE_STAGE)
void gui_update_dbu(float dbu_l, float dbu_r)
{
    s_latest_dbu_l = dbu_l;
    s_latest_dbu_r = dbu_r;
}
#endif

void gui_set_wifi_connected(bool connected)
{
    s_wifi_tel.connected = connected;
}

void gui_set_espnow_connected(bool connected)
{
    s_espnow_tel.connected = connected;
}

void gui_set_tunnel_state(uint8_t state)
{
    s_sys.tunnel_state = state;
}

void gui_set_sync_active(bool active)
{
    s_sys.sync_active = active;
}