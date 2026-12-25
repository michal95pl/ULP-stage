#include "mobile_state.h"
#include "cJSON.h"
#include <string.h>

static mobile_state_t s_state = {
    .synch = false,
    .binds_enabled = false,
    .binds = {
        MOBILE_BINDS_FLASH,
        MOBILE_BINDS_EQ,
        MOBILE_BINDS_RAINBOW,
    },
    .bind_colors = {
        { .r = 255, .g = 0,   .b = 0 },
        { .r = 0,   .g = 255, .b = 0 },
        { .r = 0,   .g = 0,   .b = 255 },
    },
    .display_data = {
        .display_text = "",
        .text_color = { .r = 255, .g = 255, .b = 255 },
        .eq_color = { .r = 255, .g = 0, .b = 0 },
        .text_speed = 50,
        .display_brightness = 100,
        .display_effect = MOBILE_DISPLAY_EFFECT_MATRIX,
    },
    .strip_data = {
        .brightness = 100,
        .speed_effect = 50,
        .effect = LED_EFFECT_SOLID,
        .color1 = { .r = 0, .g = 0, .b = 0 },
        .color2 = { .r = 0, .g = 0, .b = 0 },
    },
};

mobile_state_t *mobile_state_get(void)
{
    return &s_state;
}

static cJSON *encode_rgb(const led_rgb_t *color)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }

    cJSON_AddNumberToObject(obj, "r", color->r);
    cJSON_AddNumberToObject(obj, "g", color->g);
    cJSON_AddNumberToObject(obj, "b", color->b);
    return obj;
}

static cJSON *encode_display_data(const mobile_display_data_t *display)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }

    cJSON_AddStringToObject(obj, "displayText", display->display_text);

    cJSON *text_color = encode_rgb(&display->text_color);
    if (text_color == NULL) {
        cJSON_Delete(obj);
        return NULL;
    }
    cJSON_AddItemToObject(obj, "textColor", text_color);

    cJSON_AddNumberToObject(obj, "textspeed", display->text_speed);

    cJSON *eq_color = encode_rgb(&display->eq_color);
    if (eq_color == NULL) {
        cJSON_Delete(obj);
        return NULL;
    }
    cJSON_AddItemToObject(obj, "eqColor", eq_color);
    
    cJSON_AddNumberToObject(obj, "displayBrightness", display->display_brightness);

    cJSON_AddNumberToObject(obj, "displayEffect", display->display_effect);
    return obj;
}

static cJSON *encode_strip_data(const led_effect_cfg_t *strip)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }

    cJSON_AddNumberToObject(obj, "brightness", strip->brightness);
    cJSON_AddNumberToObject(obj, "speedEffect", strip->speed_effect);
    cJSON_AddNumberToObject(obj, "effect", strip->effect);

    cJSON *c1 = encode_rgb(&strip->color1);
    cJSON *c2 = encode_rgb(&strip->color2);
    if (c1 == NULL || c2 == NULL) {
        cJSON_Delete(c1);
        cJSON_Delete(c2);
        cJSON_Delete(obj);
        return NULL;
    }

    cJSON_AddItemToObject(obj, "firstColor", c1);
    cJSON_AddItemToObject(obj, "secondColor", c2);
    return obj;
}

size_t mobile_state_encode_json(char *out_buf, size_t buf_size)
{
    if (out_buf == NULL || buf_size == 0) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddBoolToObject(root, "synch", s_state.synch);
    cJSON_AddBoolToObject(root, "bindsEnabled", s_state.binds_enabled);

    cJSON *binds_array = cJSON_AddArrayToObject(root, "binds");
    if (binds_array == NULL) {
        goto fail;
    }
    for (size_t i = 0; i < 3; i++) {
        cJSON *num = cJSON_CreateNumber(s_state.binds[i]);
        if (num == NULL || !cJSON_AddItemToArray(binds_array, num)) {
            cJSON_Delete(num);
            goto fail;
        }
    }

    cJSON *bind_colors_array = cJSON_AddArrayToObject(root, "bindColors");
    if (bind_colors_array == NULL) {
        goto fail;
    }
    for (size_t i = 0; i < 3; i++) {
        cJSON *c = encode_rgb(&s_state.bind_colors[i]);
        if (c == NULL || !cJSON_AddItemToArray(bind_colors_array, c)) {
            cJSON_Delete(c);
            goto fail;
        }
    }

    cJSON *display_obj = encode_display_data(&s_state.display_data);
    if (display_obj == NULL || !cJSON_AddItemToObject(root, "displayData", display_obj)) {
        cJSON_Delete(display_obj);
        goto fail;
    }

    cJSON *strip_obj = encode_strip_data(&s_state.strip_data);
    if (strip_obj == NULL || !cJSON_AddItemToObject(root, "stripData", strip_obj)) {
        cJSON_Delete(strip_obj);
        goto fail;
    }

    cJSON_bool ok = cJSON_PrintPreallocated(root, out_buf, (int)buf_size, false);
    cJSON_Delete(root);
    return ok ? strlen(out_buf) : -1;

    fail:
        cJSON_Delete(root);
        return -1;
}

static uint8_t s_display_frames[MOBILE_DISPLAY_MAX_FRAME_BYTES];
static size_t  s_display_frames_len = 0;

esp_err_t mobile_state_set_display_frames(const uint8_t *data, size_t len)
{
    if (data == NULL || len < 3 || len > sizeof(s_display_frames)) {
        return ESP_ERR_INVALID_SIZE;
    }
    memcpy(s_display_frames, data, len);
    s_display_frames_len = len;
    return ESP_OK;
}

size_t mobile_state_get_display_frames(uint8_t *out_buf, size_t max_len)
{
    if (out_buf == NULL || s_display_frames_len == 0 || max_len < s_display_frames_len) {
        return 0;
    }
    memcpy(out_buf, s_display_frames, s_display_frames_len);
    return s_display_frames_len;
}