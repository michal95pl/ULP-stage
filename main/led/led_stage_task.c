#include "led_stage_task.h"
#include "led_color.h"
#include "led_effects_digital.h"
#include "ws2812.h"
#include "stage_state.h"
#include "app_utils.h"
#include "audio_dsp.h"
#include "analog_led.h"
#include "led_effects_analog.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include <stdbool.h>
#include <string.h>

#define STAGE_DIGITAL_STRIP_COUNT   2
#define STAGE_LEDS_PER_STRIP        150
#define STAGE_STRIP_0_GPIO          GPIO_NUM_38
#define STAGE_STRIP_1_GPIO          GPIO_NUM_39

#define STAGE_ANALOG_STRIP_COUNT    2
#define STAGE_ANALOG_0_UART         UART_NUM_1
#define STAGE_ANALOG_1_UART         UART_NUM_2
#define STAGE_ANALOG_0_TX_GPIO      GPIO_NUM_40
#define STAGE_ANALOG_1_TX_GPIO      GPIO_NUM_41

#define STARTUP_DURATION_MS         1500
#define STARTUP_COLOR               ((led_rgb_t){ .r = 255, .g = 255, .b = 255 })
#define STARTUP_BRIGHTNESS          100
#define RENDER_FRAME_PERIOD_MS      16

static ws2812_strip_t s_digital_strips[STAGE_DIGITAL_STRIP_COUNT];
static analog_led_t s_analog_strips[STAGE_ANALOG_STRIP_COUNT];

static uint8_t s_pixel_buf[STAGE_DIGITAL_STRIP_COUNT][2][STAGE_LEDS_PER_STRIP * 3];
static uint8_t s_render_buf_idx[STAGE_DIGITAL_STRIP_COUNT] = {0};
static float   s_digital_phase[STAGE_DIGITAL_STRIP_COUNT]  = {0.0f};

static led_analog_state_t s_analog_state[STAGE_ANALOG_STRIP_COUNT]    = {0};
static float s_analog_phase[STAGE_ANALOG_STRIP_COUNT]    = {0.0f};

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

        uint8_t *shared_buf = s_pixel_buf[0][s_render_buf_idx[0]];
        led_effects_digital_render_startup(shared_buf, STAGE_LEDS_PER_STRIP, STARTUP_COLOR, STARTUP_BRIGHTNESS, progress);

        bool any_sent = false;
        for (int i = 0; i < STAGE_DIGITAL_STRIP_COUNT; i++) {
            if (!ws2812_is_busy(&s_digital_strips[i]) && ws2812_send_async(&s_digital_strips[i], shared_buf, STAGE_LEDS_PER_STRIP * 3) == ESP_OK) {
                any_sent = true;
            }
        }

        if (any_sent) {
            s_render_buf_idx[0] ^= 1;
        }

        uint8_t startup_rgb[3];
        led_effects_analog_render_startup(startup_rgb, STARTUP_COLOR, STARTUP_BRIGHTNESS, progress);

        for (int i = 0; i < STAGE_ANALOG_STRIP_COUNT; i++) {
            if (!analog_led_is_busy(&s_analog_strips[i])) {
                analog_led_send_async(&s_analog_strips[i], startup_rgb[0], startup_rgb[1], startup_rgb[2]);
            }
        }

        vTaskDelayUntil(last_wake_time, pdMS_TO_TICKS(RENDER_FRAME_PERIOD_MS));
    }
}

static void render_active_effects(const stage_state_t *state, uint32_t dt_ms)
{
    static float bass_bands[5];
    float vu_levels[2] = {0.0f, 0.0f};

    get_bass_bands(bass_bands);
    get_vu_levels(&vu_levels[0], &vu_levels[1]);

    for (int i = 0; i < STAGE_DIGITAL_STRIP_COUNT; i++) {
        const led_effect_cfg_t *cfg = &state->addressable_strips[i];

        s_digital_phase[i] = led_step_phase(s_digital_phase[i], dt_ms, cfg->speed_effect);

        uint8_t buf_idx = s_render_buf_idx[i];
        uint8_t *target_buf = s_pixel_buf[i][buf_idx];

        led_effects_digital_render(target_buf, STAGE_LEDS_PER_STRIP, cfg, bass_bands, 5, vu_levels[1], s_digital_phase[i]);

        if (!ws2812_is_busy(&s_digital_strips[i])) {
            if (ws2812_send_async(&s_digital_strips[i], target_buf, STAGE_LEDS_PER_STRIP * 3) == ESP_OK) {
                s_render_buf_idx[i] ^= 1;
            }
        }
    }


    for (int i = 0; i < STAGE_ANALOG_STRIP_COUNT; i++) {
        const led_effect_cfg_t *cfg = &state->analog_strips[i];

        s_analog_phase[i] = led_step_phase(s_analog_phase[i], dt_ms, cfg->speed_effect);

        uint8_t rgb[3];
        led_effects_analog_render(rgb, cfg, &s_analog_state[i], bass_bands, 5, vu_levels[1], s_analog_phase[i]);

        if (!analog_led_is_busy(&s_analog_strips[i])) {
            analog_led_send_async(&s_analog_strips[i], rgb[0], rgb[1], rgb[2]);
        }
    }
}

static void led_stage_render_task(void *arg)
{
    TickType_t last_wake_time = xTaskGetTickCount();
    uint32_t last_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);

    run_startup_animation(&last_wake_time, &last_ms);

    stage_state_t state_copy;
    memset(&state_copy, 0, sizeof(state_copy));

    while (1) {
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000ULL);
        uint32_t dt_ms  = now_ms - last_ms;
        last_ms = now_ms;

        state_copy = *stage_state_get();
        render_active_effects(&state_copy, dt_ms);

        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(RENDER_FRAME_PERIOD_MS));
    }
}

esp_err_t led_stage_task_start(void)
{
    const gpio_num_t gpios[STAGE_DIGITAL_STRIP_COUNT] = {
        STAGE_STRIP_0_GPIO,
        STAGE_STRIP_1_GPIO,
    };

    for (int i = 0; i < STAGE_DIGITAL_STRIP_COUNT; i++) {
        CHECK_ERR(ws2812_init(&s_digital_strips[i], gpios[i], false));
    }

    const uart_port_t analog_uarts[STAGE_ANALOG_STRIP_COUNT] = {
        STAGE_ANALOG_0_UART,
        STAGE_ANALOG_1_UART,
    };
    const gpio_num_t analog_tx_gpios[STAGE_ANALOG_STRIP_COUNT] = {
        STAGE_ANALOG_0_TX_GPIO,
        STAGE_ANALOG_1_TX_GPIO,
    };

    for (int i = 0; i < STAGE_ANALOG_STRIP_COUNT; i++) {
        CHECK_ERR(analog_led_init(&s_analog_strips[i], analog_uarts[i], analog_tx_gpios[i]));
    }

    BaseType_t res = xTaskCreatePinnedToCore(
        led_stage_render_task,
        "led_stage_task",
        4096,
        NULL,
        5,
        NULL,
        1
    );

    return (res == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}