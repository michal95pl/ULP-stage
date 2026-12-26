#include "led_effects_display.h"
#include "led_color.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include "font5x5.h"

#define DISPLAY_STARTUP_SCAN_COLOR  ((led_rgb_t){ .r = 255, .g = 255, .b = 255 })
#define DISPLAY_STARTUP_FILL_COLOR  ((led_rgb_t){ .r = 0,   .g = 80,  .b = 255 })

#define DISPLAY_EQ_SMOOTH_ALPHA 0.35f
#define DISPLAY_CHAR_STEP (DISPLAY_FONT_W + 1)

#define DISPLAY_STARTUP_SCAN_END    0.38f
#define DISPLAY_STARTUP_FILL_END    0.70f
#define DISPLAY_STARTUP_TRAIL_LEN   4


static inline uint16_t xy_to_index(uint8_t x, uint8_t y)
{
    uint8_t row = (x & 1U) ? (uint8_t)(LED_DISPLAY_HEIGHT - 1U - y) : y;
    return (uint16_t)x * LED_DISPLAY_HEIGHT + (uint16_t)row;
}

static inline void write_pixel_grb(uint8_t *buf, uint16_t idx, led_rgb_t c, uint8_t brightness)
{
    uint8_t b = brightness >> 3;
    size_t offset = (size_t)idx * 3U;
    buf[offset + 0] = led_scale_brightness(c.g, b);
    buf[offset + 1] = led_scale_brightness(c.r, b);
    buf[offset + 2] = led_scale_brightness(c.b, b);
}

static const uint8_t *find_glyph(char c)
{
    size_t count = sizeof(s_font) / sizeof(s_font[0]);

    for (size_t i = 0; i < count; i++) {
        if (s_font[i].ch == c) {
            return s_font[i].rows;
        }
    }
    return s_font[0].rows;
}

static float interp_band(const float *bands, uint16_t band_count, float pos)
{
    if (band_count == 1) {
        return bands[0];
    }

    float idx_f = pos * (float)(band_count - 1U);
    uint16_t i0 = (uint16_t)idx_f;
    uint16_t i1 = (i0 + 1U < band_count) ? (i0 + 1U) : i0;
    float frac  = idx_f - (float)i0;

    return bands[i0] + (bands[i1] - bands[i0]) * frac;
}

static void render_matrix_from_state(uint8_t *out_grb_buf, const mobile_display_data_t *cfg, const uint8_t *frames_buf, size_t frames_len)
{
    memset(out_grb_buf, 0, (size_t)LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT * 3U);

    if (!frames_buf || frames_len < 3U) {
        return;
    }

    uint8_t page_w = frames_buf[0]; // 8
    uint8_t page_h = frames_buf[1]; // 8
    uint8_t max_pages = frames_buf[2]; // 4
    size_t  page_size = (size_t)page_w * page_h * 3U;

    if (page_w == 0 || page_h != LED_DISPLAY_HEIGHT || (uint16_t)page_w * max_pages != LED_DISPLAY_WIDTH || frames_len < 3U + (size_t)max_pages * page_size) {
        return;
    }

    for (uint8_t p = 0; p < max_pages; p++) {
        const uint8_t *page_src = &frames_buf[3U + (size_t)p * page_size];

        for (uint8_t y = 0; y < page_h; y++) {
            for (uint8_t lx = 0; lx < page_w; lx++) {
                size_t src_off = ((size_t)y * page_w + lx) * 3U;
                led_rgb_t c = {
                    .r = page_src[src_off + 0],
                    .g = page_src[src_off + 1],
                    .b = page_src[src_off + 2],
                };

                uint8_t global_x = (uint8_t)(p * page_w + lx);
                uint16_t dst_idx = xy_to_index(global_x, y);
                write_pixel_grb(out_grb_buf, dst_idx, c, cfg->display_brightness);
            }
        }
    }
}

static void render_audio_eq(uint8_t *out_grb_buf, const mobile_display_data_t *cfg, led_display_state_t *state, const float *audio_bands, uint16_t band_count)
{
    memset(out_grb_buf, 0, (size_t)LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT * 3U);

    for (uint8_t x = 0; x < LED_DISPLAY_WIDTH; x++) {
        float pos = (float)x / (float)(LED_DISPLAY_WIDTH - 1U);
        float val = interp_band(audio_bands, band_count, pos);

        if (val < 0.0f) val = 0.0f;
        if (val > 1.0f) val = 1.0f;

        if (state != NULL) {
            state->eq_smooth[x] += (val - state->eq_smooth[x]) * DISPLAY_EQ_SMOOTH_ALPHA;
            val = state->eq_smooth[x];
        }

        float lit_f = val * (float)LED_DISPLAY_HEIGHT;
        uint8_t full_row = (uint8_t)lit_f;
        float frac = lit_f - (float)full_row;

        for (uint8_t row = 0; row < full_row && row < LED_DISPLAY_HEIGHT; row++) {
            uint8_t y = (uint8_t)(LED_DISPLAY_HEIGHT - 1U - row);
            uint16_t idx = xy_to_index(x, y);
            write_pixel_grb(out_grb_buf, idx, cfg->eq_color, cfg->display_brightness);
        }

        if (full_row < LED_DISPLAY_HEIGHT && frac > 0.05f) {
            uint8_t y = (uint8_t)(LED_DISPLAY_HEIGHT - 1U - full_row);
            uint8_t tip_br = (uint8_t)((float)cfg->display_brightness * frac + 0.5f);
            uint16_t idx = xy_to_index(x, y);
            write_pixel_grb(out_grb_buf, idx, cfg->eq_color, tip_br);
        }
    }
}

static void render_text(uint8_t *out_grb_buf, const mobile_display_data_t *cfg, led_display_state_t *state, uint32_t dt_ms)
{
    memset(out_grb_buf, 0, (size_t)LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT * 3U);

    size_t text_len = strlen(cfg->display_text);
    if (text_len == 0) {
        return;
    }

    int total_text_w = (int)text_len * DISPLAY_CHAR_STEP;
    int scroll_px = 0;

   if (total_text_w <= (int)LED_DISPLAY_WIDTH) {
        if (state != NULL) {
            state->text_offset_x = 0.0f;
        }
        scroll_px = -((int)LED_DISPLAY_WIDTH - total_text_w) / 2;
    } else if (state != NULL && cfg->text_speed > 0) {
        // 1..100 -> 0.2 ... 20px/s
        float px_per_sec = (float)cfg->text_speed * 0.2f;
        state->text_offset_x += (dt_ms * 0.001f) * px_per_sec;

        float loop_len = (float)(total_text_w + (int)LED_DISPLAY_WIDTH);
        if (state->text_offset_x >= loop_len) {
            state->text_offset_x = fmodf(state->text_offset_x, loop_len);
        }
        scroll_px = (int)state->text_offset_x - (int)LED_DISPLAY_WIDTH;
    }

    int y_start = (LED_DISPLAY_HEIGHT > DISPLAY_FONT_H)
        ? ((int)(LED_DISPLAY_HEIGHT - DISPLAY_FONT_H) / 2)
        : 0;

    for (size_t ci = 0; ci < text_len; ci++) {
        int char_x = (int)ci * DISPLAY_CHAR_STEP - scroll_px;

        if (char_x + DISPLAY_FONT_W <= 0 || char_x >= (int)LED_DISPLAY_WIDTH) {
            continue;
        }

        const uint8_t *glyph = find_glyph(cfg->display_text[ci]);

        for (int row = 0; row < DISPLAY_FONT_H; row++) {
            int y = y_start + row;
            if (y < 0 || y >= (int)LED_DISPLAY_HEIGHT) {
                continue;
            }

            uint8_t bits = glyph[row];
            for (int col = 0; col < DISPLAY_FONT_W; col++) {
                if ((bits & (1U << (DISPLAY_FONT_W - 1 - col))) == 0) {
                    continue;
                }
                int x = char_x + col;
                if (x >= 0 && x < (int)LED_DISPLAY_WIDTH) {
                    uint16_t idx = xy_to_index((uint8_t)x, (uint8_t)y);
                    write_pixel_grb(out_grb_buf, idx, cfg->text_color, cfg->display_brightness);
                }
            }
        }
    }
}

void led_effects_display_render(uint8_t *out_grb_buf, const mobile_display_data_t *cfg, led_display_state_t *state, const uint8_t *frames_buf, size_t frames_len, const float *audio_bands, uint16_t band_count, uint32_t dt_ms)
{
    if (!out_grb_buf || !cfg) {
        return;
    }

    switch (cfg->display_effect) {
    case MOBILE_DISPLAY_EFFECT_MATRIX:
        render_matrix_from_state(out_grb_buf, cfg, frames_buf, frames_len);
        break;

    case MOBILE_DISPLAY_EFFECT_AUDIO_EQ:
        render_audio_eq(out_grb_buf, cfg, state, audio_bands, band_count);
        break;

    case MOBILE_DISPLAY_EFFECT_TEXT:
        render_text(out_grb_buf, cfg, state, dt_ms);
        break;

    default:
        memset(out_grb_buf, 0, (size_t)LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT * 3U);
        break;
    }
}

static void draw_column(uint8_t *buf, uint8_t x, led_rgb_t c, uint8_t brightness)
{
    for (uint8_t y = 0; y < LED_DISPLAY_HEIGHT; y++) {
        write_pixel_grb(buf, xy_to_index(x, y), c, brightness);
    }
}

void led_effects_display_render_startup(uint8_t *out_grb_buf, uint8_t brightness, float progress)
{
    if (!out_grb_buf) {
        return;
    }

    memset(out_grb_buf, 0, (size_t)LED_DISPLAY_WIDTH * LED_DISPLAY_HEIGHT * 3U);

    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;

    if (progress < DISPLAY_STARTUP_SCAN_END) {
        float t = progress / DISPLAY_STARTUP_SCAN_END;
        int head_x = (int)(t * (float)(LED_DISPLAY_WIDTH - 1) + 0.5f);

        for (int k = 0; k < DISPLAY_STARTUP_TRAIL_LEN; k++) {
            int x = head_x - k;
            if (x < 0 || x >= LED_DISPLAY_WIDTH) {
                continue;
            }
            float factor = 1.0f - ((float)k / (float)DISPLAY_STARTUP_TRAIL_LEN);
            uint8_t col_br = (uint8_t)((float)brightness * factor + 0.5f);
            draw_column(out_grb_buf, (uint8_t)x, DISPLAY_STARTUP_SCAN_COLOR, col_br);
        }
        return;
    }

    if (progress < DISPLAY_STARTUP_FILL_END) {
        float t = (progress - DISPLAY_STARTUP_SCAN_END) / (DISPLAY_STARTUP_FILL_END - DISPLAY_STARTUP_SCAN_END);
        int fill_left = (LED_DISPLAY_WIDTH - 1) - (int)(t * (float)(LED_DISPLAY_WIDTH - 1) + 0.5f);
        if (fill_left < 0) fill_left = 0;

        led_rgb_t edge_color = led_lerp_rgb(DISPLAY_STARTUP_FILL_COLOR, DISPLAY_STARTUP_SCAN_COLOR, 0.75f);

        for (int x = fill_left; x < LED_DISPLAY_WIDTH; x++) {
            led_rgb_t col_color = (x == fill_left) ? edge_color : DISPLAY_STARTUP_FILL_COLOR;
            draw_column(out_grb_buf, (uint8_t)x, col_color, brightness);
        }
        return;
    }

    float fade_t = (progress - DISPLAY_STARTUP_FILL_END) / (1.0f - DISPLAY_STARTUP_FILL_END);
    uint8_t cur_br = (uint8_t)((float)brightness * (1.0f - fade_t) + 0.5f);

    for (uint8_t x = 0; x < LED_DISPLAY_WIDTH; x++) {
        draw_column(out_grb_buf, x, DISPLAY_STARTUP_FILL_COLOR, cur_br);
    }
}