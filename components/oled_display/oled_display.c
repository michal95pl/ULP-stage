#include "oled_display.h"

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "font8x8_basic.h"
#include "sdkconfig.h"

#define OLED_WIDTH   128

#if defined(CONFIG_DEVICE_MOBILE)
    #define OLED_HEIGHT  32
#else
    #define OLED_HEIGHT  64
#endif

#define OLED_PAGES   (OLED_HEIGHT / 8)
#define OLED_FB_SIZE (OLED_WIDTH * OLED_PAGES)

#define OLED_I2C_TIMEOUT_MS  1000
#define OLED_CTRL_CMD_STREAM 0x00
#define OLED_CTRL_DATA_STREAM 0x40

#if defined(CONFIG_DEVICE_MOBILE)
    #define OLED_MUX_RATIO  0x1F
    #define OLED_COM_PINS   0x02
#else
    #define OLED_MUX_RATIO  0x3F
    #define OLED_COM_PINS   0x12
#endif

static i2c_master_dev_handle_t s_dev = NULL;

static uint8_t s_tx_buf[1 + OLED_FB_SIZE];
static uint8_t *const s_fb = &s_tx_buf[1];

static const uint8_t s_init_cmds[] = {
    0xAE,                   // Display OFF (sleep mode)
    0xA8, OLED_MUX_RATIO,   // Multiplex ratio: 1/32 for 128x32, 1/64 for 128x64
    0xD3, 0x00,             // Display offset: 0
    0x40,                   // Start line: 0
    0xA1,                   // Segment re-map (col 127 -> SEG0)
    0xC8,                   // COM output scan direction (remapped)
    0xD5, 0x80,             // Display clock divide ratio / oscillator freq
    0xDA, OLED_COM_PINS,    // COM pins hardware config (0x02 for 128x32, 0x12 for 128x64)
    0x81, 0xFF,             // Contrast: max
    0xA4,                   // Resume to RAM content display
    0xDB, 0x40,             // VCOMH deselect level (~0.77 * Vcc)
    0x8D, 0x14,             // Enable charge pump
    0x2E,                   // Deactivate scroll
    0xA6,                   // Normal display (not inverted)
    0x20, 0x00,             // Memory addressing mode: Horizontal
    0xAF                    // Display ON
};

static esp_err_t send_cmds(const uint8_t *cmds, size_t len)
{
    if (s_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t buf[32];
    if (len + 1 > sizeof(buf)) {
        return ESP_ERR_INVALID_SIZE;
    }

    buf[0] = OLED_CTRL_CMD_STREAM;
    memcpy(&buf[1], cmds, len);
    return i2c_master_transmit(s_dev, buf, len + 1, OLED_I2C_TIMEOUT_MS);
}

esp_err_t oled_init(i2c_master_dev_handle_t dev_handle)
{
    if (dev_handle == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    s_dev = dev_handle;
    s_tx_buf[0] = OLED_CTRL_DATA_STREAM;

    esp_err_t err = send_cmds(s_init_cmds, sizeof(s_init_cmds));
    if (err != ESP_OK) {
        return err;
    }

    oled_clear();
    return oled_flush();
}

esp_err_t oled_flush(void)
{
    if (s_dev == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    static const uint8_t addr_cmds[] = {
        0x21, 0, OLED_WIDTH - 1,
        0x22, 0, OLED_PAGES - 1
    };

    esp_err_t err = send_cmds(addr_cmds, sizeof(addr_cmds));
    if (err != ESP_OK) {
        return err;
    }

    s_tx_buf[0] = OLED_CTRL_DATA_STREAM;
    return i2c_master_transmit(s_dev, s_tx_buf, sizeof(s_tx_buf), OLED_I2C_TIMEOUT_MS);
}

void oled_clear(void)
{
    memset(s_fb, 0x00, OLED_FB_SIZE);
}

void oled_draw_pixel(uint8_t x, uint8_t y, bool on)
{
    if (x >= OLED_WIDTH || y >= OLED_HEIGHT) {
        return;
    }

    uint16_t idx = (uint16_t)(y / 8) * OLED_WIDTH + x;
    uint8_t mask = (uint8_t)(1U << (y % 8));

    if (on) {
        s_fb[idx] |= mask;
    } else {
        s_fb[idx] &= (uint8_t)(~mask);
    }
}

void oled_draw_hline(uint8_t x, uint8_t y, uint8_t w, bool on)
{
    for (uint8_t dx = 0; dx < w; dx++) {
        oled_draw_pixel(x + dx, y, on);
    }
}

void oled_draw_vline(uint8_t x, uint8_t y, uint8_t h, bool on)
{
    for (uint8_t dy = 0; dy < h; dy++) {
        oled_draw_pixel(x, y + dy, on);
    }
}

void oled_draw_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, bool on)
{
    if (w == 0 || h == 0) {
        return;
    }
    oled_draw_hline(x, y, w, on);
    oled_draw_hline(x, y + h - 1, w, on);
    oled_draw_vline(x, y, h, on);
    oled_draw_vline(x + w - 1, y, h, on);
}

void oled_fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, bool on)
{
    for (uint8_t dx = 0; dx < w; dx++) {
        for (uint8_t dy = 0; dy < h; dy++) {
            oled_draw_pixel(x + dx, y + dy, on);
        }
    }
}

void oled_draw_text(uint8_t col_x, uint8_t page_y, const char *text)
{
    if (text == NULL || page_y >= OLED_PAGES || col_x >= (OLED_WIDTH / 8)) {
        return;
    }

    uint16_t offset = (uint16_t)page_y * OLED_WIDTH + (uint16_t)col_x * 8;
    for (size_t i = 0; text[i] != '\0' && (col_x + i) < (OLED_WIDTH / 8); i++) {
        memcpy(&s_fb[offset + i * 8], font8x8_basic_tr[(uint8_t)text[i]], 8);
    }
}

void oled_draw_bitmap(const uint8_t *bitmap)
{
    if (bitmap == NULL) {
        return;
    }
    memcpy(s_fb, bitmap, OLED_FB_SIZE);
}