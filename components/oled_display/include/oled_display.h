#pragma once

    #include "driver/i2c_master.h"
    #include <string.h>
    #include "freertos/FreeRTOS.h"
    #include "freertos/task.h"

    esp_err_t oled_init(i2c_master_dev_handle_t dev_handle);

    esp_err_t oled_flush(void);
    void oled_clear(void);

    void oled_draw_pixel(uint8_t x, uint8_t y, bool on);
    void oled_draw_hline(uint8_t x, uint8_t y, uint8_t w, bool on);
    void oled_draw_vline(uint8_t x, uint8_t y, uint8_t h, bool on);
    void oled_draw_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, bool on);
    void oled_fill_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, bool on);
    void oled_draw_text(uint8_t col_x, uint8_t page_y, const char *text);
    void oled_draw_bitmap(const uint8_t *bitmap);