#include "led_mobile_task.h"
#include "led_color.h"
#include "led_effects_digital.h"
#include "ws2812.h"
#include "mobile_state.h"
#include "app_utils.h"
#include "led_effects_display.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define MOBILE_STRIP_GPIO           GPIO_NUM_38
#define MOBILE_STRIP_LED_COUNT      21

#define MOBILE_KEYBOARD_GPIO        GPIO_NUM_11
#define MOBILE_KEYBOARD_LED_COUNT   3

#define MOBILE_DISPLAY_GPIO         GPIO_NUM_39
#define MOBILE_DISPLAY_LED_COUNT    (LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT)

#define STARTUP_DURATION_MS         1500
#define RENDER_FRAME_PERIOD_MS      16

#define KEYBOARD_BRIGHTNESS         50

#define MOBILE_AUDIO_BANDS 5
#define AUDIO_SYNC_TIMEOUT_MS 500

static uint8_t s_display_frames_buf[MOBILE_DISPLAY_MAX_FRAME_BYTES];
static uint8_t s_display_buf[2][MOBILE_DISPLAY_LED_COUNT * 3];
static uint8_t s_display_buf_idx = 0;
static led_display_state_t s_display_state   = {0};

static portMUX_TYPE s_audio_mux = portMUX_INITIALIZER_UNLOCKED;
static float    s_audio_bands[MOBILE_AUDIO_BANDS] = {0};
static float    s_audio_vu[2] = {0};
static uint32_t s_audio_last_rx_ms = 0;



static const led_rgb_t s_keyboard_colors[MOBILE_KEYBOARD_LED_COUNT] = {
    { .r = 255, .g = 0,   .b = 0   },
    { .r = 0,   .g = 255, .b = 0   },
    { .r = 0,   .g = 0,   .b = 255 },
};

static ws2812_strip_t s_main_strip;
static ws2812_strip_t s_keyboard_strip;
static ws2812_strip_t s_display_strip;

static uint8_t s_strip_buf[2][MOBILE_STRIP_LED_COUNT * 3];
static uint8_t s_strip_buf_idx = 0;
static float   s_strip_phase   = 0.0f;

static uint8_t s_kbd_buf[MOBILE_KEYBOARD_LED_COUNT * 3];

void led_mobile_task_update_audio(const uint8_t *payload, size_t len)
{
    const float inv255 = 1.0f / 255.0f;
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

    portENTER_CRITICAL(&s_audio_mux);
    for (int i = 0; i < MOBILE_AUDIO_BANDS; i++) {
        s_audio_bands[i] = (float)payload[i] * inv255;
    }
    s_audio_vu[0] = (float)payload[5] * inv255;
    s_audio_vu[1] = (float)payload[6] * inv255;
    s_audio_last_rx_ms = now_ms;
    portEXIT_CRITICAL(&s_audio_mux);
}

static void send_keyboard_static(void)
{
    led_effects_digital_render_custom(s_kbd_buf, MOBILE_KEYBOARD_LED_COUNT, s_keyboard_colors, KEYBOARD_BRIGHTNESS);

    if (!ws2812_is_busy(&s_keyboard_strip)) {
        ws2812_send_async(&s_keyboard_strip, s_kbd_buf, sizeof(s_kbd_buf));
    }
}

static void run_startup_animation(TickType_t *last_wake_time, uint32_t *last_ms)
{
    uint32_t elapsed_ms = 0;
    bool done = false;

    while (!done) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
        elapsed_ms += (now_ms - *last_ms);
        *last_ms = now_ms;

        float progress = (float)elapsed_ms / (float)STARTUP_DURATION_MS;
        if (progress >= 1.0f) {
            progress = 1.0f;
            done = true;
        }

        uint8_t *target_main = s_strip_buf[s_strip_buf_idx];
        led_effects_digital_render_startup(target_main, MOBILE_STRIP_LED_COUNT, (led_rgb_t){ .r = 255, .g = 255, .b = 255 }, 50, progress);

        if (!ws2812_is_busy(&s_main_strip)) {
            if (ws2812_send_async(&s_main_strip, target_main, MOBILE_STRIP_LED_COUNT * 3) == ESP_OK) {
                s_strip_buf_idx ^= 1;
            }
        }

        vTaskDelayUntil(last_wake_time, pdMS_TO_TICKS(RENDER_FRAME_PERIOD_MS));
    }
}

static void render_active_effects(const mobile_state_t *state, uint32_t dt_ms)
{
    float audio_bands[MOBILE_AUDIO_BANDS] = {0};
    float vu_r = 0.0f;
    uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

    portENTER_CRITICAL(&s_audio_mux);
    if (s_audio_last_rx_ms != 0 && (now_ms - s_audio_last_rx_ms) <= AUDIO_SYNC_TIMEOUT_MS) {
        memcpy(audio_bands, s_audio_bands, sizeof(audio_bands));
        vu_r = s_audio_vu[1];
    }
    portEXIT_CRITICAL(&s_audio_mux);

    // strip
    const led_effect_cfg_t *cfg = &state->strip_data;

    s_strip_phase = led_step_phase(s_strip_phase, dt_ms, cfg->speed_effect);

    uint8_t *target_buf = s_strip_buf[s_strip_buf_idx];
    led_effects_digital_render(target_buf, MOBILE_STRIP_LED_COUNT, cfg, audio_bands, 5, vu_r, s_strip_phase);

    if (!ws2812_is_busy(&s_main_strip)) {
        if (ws2812_send_async(&s_main_strip, target_buf, MOBILE_STRIP_LED_COUNT * 3) == ESP_OK) {
            s_strip_buf_idx ^= 1;
        }
    }

    // display
    const uint8_t *frames_ptr = NULL;
    size_t frames_len = 0;

    if (state->display_data.display_effect == MOBILE_DISPLAY_EFFECT_MATRIX) {
        frames_len = mobile_state_get_display_frames(s_display_frames_buf, sizeof(s_display_frames_buf));
        if (frames_len > 0) {
            frames_ptr = s_display_frames_buf;
        }
    }

    uint8_t *target_display = s_display_buf[s_display_buf_idx];
    led_effects_display_render(target_display, &state->display_data, &s_display_state, frames_ptr, frames_len, audio_bands, 5, dt_ms);

    if (!ws2812_is_busy(&s_display_strip)) {
        if (ws2812_send_async(&s_display_strip, target_display, sizeof(s_display_buf[0])) == ESP_OK) {
            s_display_buf_idx ^= 1;
        }
    }
}

static void led_mobile_render_task(void *arg)
{
    (void)arg;
    TickType_t last_wake_time = xTaskGetTickCount();
    uint32_t last_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

    send_keyboard_static();

    run_startup_animation(&last_wake_time, &last_ms);

    mobile_state_t state_copy;
    memset(&state_copy, 0, sizeof(state_copy));

    while (1) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
        uint32_t dt_ms  = now_ms - last_ms;
        last_ms = now_ms;

        state_copy = *mobile_state_get();
        render_active_effects(&state_copy, dt_ms);

        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(RENDER_FRAME_PERIOD_MS));
    }
}

esp_err_t led_mobile_task_start(void)
{
    CHECK_ERR(ws2812_init(&s_main_strip, MOBILE_STRIP_GPIO, false));
    CHECK_ERR(ws2812_init(&s_keyboard_strip, MOBILE_KEYBOARD_GPIO, false));
    CHECK_ERR(ws2812_init(&s_display_strip, MOBILE_DISPLAY_GPIO, true));

    BaseType_t res = xTaskCreatePinnedToCore(
        led_mobile_render_task,
        "led_mobile_task",
        4096,
        NULL,
        5,
        NULL,
        1
    );

    return (res == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}