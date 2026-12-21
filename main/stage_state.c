#include "stage_state.h"
#include "cJSON.h"
#include <string.h>

static stage_state_t s_state = {
    .synch = false,
    .eq_gain = 38,
    .eq_peak_decay = 79,
    .vu_gain = 38,
    .vu_peak_decay = 79,
    .addressable_strips = {
        [0] = { .brightness = 100, .speed_effect = 50, .color1 = { .r = 0, .g = 0, .b = 0 }, .color2 = { .r = 0, .g = 0, .b = 0 } },
        [1] = { .brightness = 100, .speed_effect = 50, .color1 = { .r = 0, .g = 0, .b = 0 }, .color2 = { .r = 0, .g = 0, .b = 0 } },
    },
    .analog_strips = {
        [0] = { .brightness = 100, .speed_effect = 50, .color1 = { .r = 0, .g = 0, .b = 0 }, .color2 = { .r = 0, .g = 0, .b = 0 } },
        [1] = { .brightness = 100, .speed_effect = 50, .color1 = { .r = 0, .g = 0, .b = 0 }, .color2 = { .r = 0, .g = 0, .b = 0 } },
    },
};

stage_state_t *stage_state_get(void)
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

static cJSON *encode_strip(const led_effect_cfg_t *strip)
{
    cJSON *obj = cJSON_CreateObject();
    if (obj == NULL) {
        return NULL;
    }

    cJSON_AddNumberToObject(obj, "brightness", strip->brightness);
    cJSON_AddNumberToObject(obj, "effect", strip->effect);
    cJSON_AddNumberToObject(obj, "speedEffect", strip->speed_effect);

    cJSON *c1 = encode_rgb(&strip->color1);
    cJSON *c2 = encode_rgb(&strip->color2);
    if (c1 == NULL || c2 == NULL) {
        cJSON_Delete(c1);
        cJSON_Delete(c2);
        cJSON_Delete(obj);
        return NULL;
    }

    cJSON_AddItemToObject(obj, "color1", c1);
    cJSON_AddItemToObject(obj, "color2", c2);
    return obj;
}

size_t stage_state_encode_json(char *out_buf, size_t buf_size)
{
    if (out_buf == NULL || buf_size == 0) {
        return -1;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return -1;
    }

    cJSON_AddBoolToObject(root, "synch", s_state.synch);
    cJSON_AddNumberToObject(root, "eqGain", s_state.eq_gain);
    cJSON_AddNumberToObject(root, "eqPeakDecay", s_state.eq_peak_decay);
    cJSON_AddNumberToObject(root, "vuGain", s_state.vu_gain);
    cJSON_AddNumberToObject(root, "vuPeakDecay", s_state.vu_peak_decay);

    cJSON *addr_arr = cJSON_AddArrayToObject(root, "addressableStrips");
    cJSON *analog_arr = cJSON_AddArrayToObject(root, "analogStrips");
    if (addr_arr == NULL || analog_arr == NULL) {
        cJSON_Delete(root);
        return -1;
    }

    for (int i = 0; i < STAGE_DIGITAL_LED_COUNT; i++) {
        cJSON *item = encode_strip(&s_state.addressable_strips[i]);
        if (item == NULL) {
            cJSON_Delete(root);
            return -1;
        }
        cJSON_AddItemToArray(addr_arr, item);
    }

    for (int i = 0; i < STAGE_ANALOG_LED_COUNT; i++) {
        cJSON *item = encode_strip(&s_state.analog_strips[i]);
        if (item == NULL) {
            cJSON_Delete(root);
            return -1;
        }
        cJSON_AddItemToArray(analog_arr, item);
    }

    cJSON_bool ok = cJSON_PrintPreallocated(root, out_buf, (int)buf_size, false);
    cJSON_Delete(root);

    return ok ? strlen(out_buf) : -1;
}