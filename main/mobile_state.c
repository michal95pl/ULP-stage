#include "mobile_state.h"
#include "cJSON.h"
#include <string.h>

static mobile_state_t s_state = {
    .synch = false,
    .display_data = {
        .display_text = "",
        .text_color = { .r = 255, .g = 255, .b = 255 },
        .display_brightness = 100,
        .display_effect = MOBILE_DISPLAY_EFFECT_MATRIX,
    },
    .strip_data = {
        .brightness = 100,
        .speed_effect = 50,
        .effect = MOBILE_STRIP_EFFECT_COLOR,
        .first_color = { .r = 255, .g = 255, .b = 255 },
        .second_color = { .r = 0, .g = 0, .b = 0 },
    },
};

mobile_state_t *mobile_state_get(void)
{
    return &s_state;
}

static cJSON *encode_rgb(const mobile_rgb_t *color)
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

    cJSON_AddNumberToObject(obj, "displayBrightness", display->display_brightness);
    cJSON_AddNumberToObject(obj, "displayEffect", display->display_effect);
    return obj;
}

static cJSON *encode_strip_data(const mobile_strip_data_t *strip)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }

    cJSON_AddNumberToObject(obj, "brightness", strip->brightness);
    cJSON_AddNumberToObject(obj, "speedEffect", strip->speed_effect);
    cJSON_AddNumberToObject(obj, "effect", strip->effect);

    cJSON *c1 = encode_rgb(&strip->first_color);
    cJSON *c2 = encode_rgb(&strip->second_color);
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

    cJSON *display_obj = encode_display_data(&s_state.display_data);
    cJSON *strip_obj = encode_strip_data(&s_state.strip_data);
    if (display_obj == NULL || strip_obj == NULL) {
        cJSON_Delete(display_obj);
        cJSON_Delete(strip_obj);
        cJSON_Delete(root);
        return -1;
    }

    cJSON_AddItemToObject(root, "displayData", display_obj);
    cJSON_AddItemToObject(root, "stripData", strip_obj);

    cJSON_bool ok = cJSON_PrintPreallocated(root, out_buf, (int)buf_size, false);
    cJSON_Delete(root);

    return ok ? strlen(out_buf) : -1;
}