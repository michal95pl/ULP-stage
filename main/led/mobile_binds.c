#include "mobile_binds.h"
#include "led_color.h"
#include "driver/gpio.h"
#include <stdbool.h>
#include <string.h>

#define MOBILE_BIND_BTN_COUNT   3

#define KBD_BRIGHTNESS_IDLE     40
#define KBD_BRIGHTNESS_ACTIVE   100
#define KBD_BRIGHTNESS_DIM      15

static const gpio_num_t s_btn_gpios[MOBILE_BIND_BTN_COUNT] = {
    GPIO_NUM_14,
    GPIO_NUM_13,
    GPIO_NUM_12
};

static bool s_prev_pressed[MOBILE_BIND_BTN_COUNT] = {false};
static int8_t s_toggled_idx = MOBILE_BIND_NONE;
static int8_t s_active_idx = MOBILE_BIND_NONE;
static led_effect_cfg_t s_last_app_strip = {0};

void mobile_binds_init(void)
{
    gpio_config_t io_conf = {
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
        .pin_bit_mask = 0,
    };

    for (int8_t i = 0; i < MOBILE_BIND_BTN_COUNT; i++) {
        io_conf.pin_bit_mask |= (1ULL << s_btn_gpios[i]);
    }
    gpio_config(&io_conf);
}

void mobile_binds_update(const mobile_state_t *raw_state)
{
    if (memcmp(&s_last_app_strip, &raw_state->strip_data, sizeof(led_effect_cfg_t)) != 0) {
        s_last_app_strip = raw_state->strip_data;
        s_toggled_idx = MOBILE_BIND_NONE;
    }

    if (!raw_state->binds_enabled) {
        s_toggled_idx = MOBILE_BIND_NONE;
        s_active_idx  = MOBILE_BIND_NONE;
        memset(s_prev_pressed, 0, sizeof(s_prev_pressed));
        return;
    }

    int8_t hold_idx = MOBILE_BIND_NONE;

    for (int8_t i = 0; i < MOBILE_BIND_BTN_COUNT; i++) {
        bool pressed = (gpio_get_level(s_btn_gpios[i]) == 0);
        bool just_pressed = pressed && !s_prev_pressed[i];
        s_prev_pressed[i] = pressed;

        if (raw_state->binds[i] == MOBILE_BINDS_FLASH) {
            if (pressed) {
                hold_idx = i;
            }
        } else if (just_pressed) {
            s_toggled_idx = (s_toggled_idx == i) ? MOBILE_BIND_NONE : i;
        }
    }

    s_active_idx = (hold_idx != MOBILE_BIND_NONE) ? hold_idx : s_toggled_idx;
}

void mobile_binds_apply(mobile_state_t *state_copy)
{
    if (!state_copy->binds_enabled) {
        return;
    }

    for (int i = 0; i < MOBILE_BIND_BTN_COUNT; i++) {
        uint8_t scale = (i == s_active_idx) ? KBD_BRIGHTNESS_ACTIVE : KBD_BRIGHTNESS_IDLE;

        state_copy->bind_colors[i].r = led_scale_brightness(state_copy->bind_colors[i].r, scale);
        state_copy->bind_colors[i].g = led_scale_brightness(state_copy->bind_colors[i].g, scale);
        state_copy->bind_colors[i].b = led_scale_brightness(state_copy->bind_colors[i].b, scale);
    }

    if (s_active_idx == MOBILE_BIND_NONE) {
        return;
    }

    mobile_binds_t action = state_copy->binds[s_active_idx];

    switch (action) {
    case MOBILE_BINDS_FLASH:
        state_copy->strip_data.effect = LED_EFFECT_SOLID;
        state_copy->strip_data.color1 = (led_rgb_t){ .r = 255, .g = 255, .b = 255 };
        state_copy->strip_data.brightness = 80;
        break;

    case MOBILE_BINDS_EQ:
        state_copy->strip_data.effect = LED_EFFECT_AUDIO_EQ;
        break;

    case MOBILE_BINDS_RAINBOW:
        state_copy->strip_data.effect = LED_EFFECT_RAINBOW;
        state_copy->strip_data.color1 = (led_rgb_t){ .r = 255, .g = 0, .b = 0 };
        state_copy->strip_data.color2 = (led_rgb_t){ .r = 255, .g = 0, .b = 0 };
        break;

    default:
        break;
    }
}