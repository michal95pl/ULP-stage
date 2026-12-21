#include "led_mobile_task.h"
#include "led_color.h"
#include "led_effects_digital.h"
#include "ws2812.h"
#include "mobile_state.h"
#include "app_utils.h"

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

#define STARTUP_DURATION_MS         1500
#define RENDER_FRAME_PERIOD_MS      16

#define KEYBOARD_BRIGHTNESS         50

static const led_rgb_t s_keyboard_colors[MOBILE_KEYBOARD_LED_COUNT] = {
    { .r = 255, .g = 0,   .b = 0   },
    { .r = 0,   .g = 255, .b = 0   },
    { .r = 0,   .g = 0,   .b = 255 },
};

static ws2812_strip_t s_main_strip;
static ws2812_strip_t s_keyboard_strip;

static uint8_t s_main_buf[2][MOBILE_STRIP_LED_COUNT * 3];
static uint8_t s_main_buf_idx = 0;
static float   s_main_phase   = 0.0f;

static uint8_t s_kbd_buf[MOBILE_KEYBOARD_LED_COUNT * 3];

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

        uint8_t *target_main = s_main_buf[s_main_buf_idx];
        led_effects_digital_render_startup(target_main, MOBILE_STRIP_LED_COUNT, (led_rgb_t){ .r = 255, .g = 255, .b = 255 }, 100, progress);

        if (!ws2812_is_busy(&s_main_strip)) {
            if (ws2812_send_async(&s_main_strip, target_main, MOBILE_STRIP_LED_COUNT * 3) == ESP_OK) {
                s_main_buf_idx ^= 1;
            }
        }

        vTaskDelayUntil(last_wake_time, pdMS_TO_TICKS(RENDER_FRAME_PERIOD_MS));
    }
}

static void render_active_effects(const mobile_state_t *state, uint32_t dt_ms)
{
    const led_effect_cfg_t *cfg = &state->strip_data;

    s_main_phase = led_step_phase(s_main_phase, dt_ms, 30);

    uint8_t *target_buf = s_main_buf[s_main_buf_idx];
    led_effects_digital_render(target_buf, MOBILE_STRIP_LED_COUNT, cfg, s_main_phase);

    if (!ws2812_is_busy(&s_main_strip)) {
        if (ws2812_send_async(&s_main_strip, target_buf, MOBILE_STRIP_LED_COUNT * 3) == ESP_OK) {
            s_main_buf_idx ^= 1;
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
    CHECK_ERR(ws2812_init(&s_main_strip, MOBILE_STRIP_GPIO));
    CHECK_ERR(ws2812_init(&s_keyboard_strip, MOBILE_KEYBOARD_GPIO));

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