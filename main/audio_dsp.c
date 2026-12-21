#include "audio_dsp.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "esp_dsp.h"
#include "gui_manager.h"
#include "stage_state.h"

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

#define FULL_SCALE_24BIT_INV (1.0f / 8388608.0f)
#define DB_MIN (-60.0f)
#define DB_MAX (0.0f)
#define MIN_MEAN_SQ (1e-6f) // -60 dB

#define AUDIO_DSP_BASS_BANDS 5

#define EQ_GAIN_MIN    1.0f
#define EQ_GAIN_MAX    40.0f
#define EQ_DECAY_MIN   0.80f
#define EQ_DECAY_MAX   0.99f

static const char *TAG = "AUDIO_DSP";

static float s_aa_coef[2][5], s_aa_w[2][2];
static float s_bp_coef[AUDIO_DSP_BASS_BANDS][5], s_bp_w[AUDIO_DSP_BASS_BANDS][2][2];
static float s_peaks[AUDIO_DSP_BASS_BANDS];

static float s_bass_bands[AUDIO_DSP_BASS_BANDS];

static portMUX_TYPE s_dsp_mux = portMUX_INITIALIZER_UNLOCKED;

static inline float map_percent(float raw, float min_val, float max_val)
{
    if (raw < 0.0f) raw = 0.0f;
    if (raw > 100.0f) raw = 100.0f;
    return min_val + (raw / 100.0f) * (max_val - min_val);
}

static float calc_rms_db(const int32_t *samples, size_t count)
{
    if (count == 0) return DB_MIN;

    float sum_sq = 0.0f;
    for (size_t i = 0; i < count; i++) {
        float s = (float)samples[i] * FULL_SCALE_24BIT_INV;
        sum_sq += s * s;
    }

    float mean_sq = sum_sq / (float)count;
    if (mean_sq <= MIN_MEAN_SQ) {
        return DB_MIN;
    }

    float db = 10.0f * log10f(mean_sq);
    if (db > DB_MAX) return DB_MAX;
    if (db < DB_MIN) return DB_MIN;
    return db;
}

static float butterworth_q(int order, int k)
{
    return 1.0f / (2.0f * sinf((float)M_PI * (2 * k + 1) / (2.0f * order)));
}

static float cascade_bpf_q(float f0, float bw, int stages)
{
    float q_single = f0 / bw;
    return q_single * sqrtf(powf(2.0f, 1.0f / stages) - 1.0f);
}

void audio_dsp_init(void)
{
    const float bands[AUDIO_DSP_BASS_BANDS][2] = {
        {  24.0f,  38.0f },
        {  40.0f,  56.0f },
        {  58.0f,  76.0f },
        {  78.0f,  98.0f },
        { 100.0f, 120.0f },
    };

    const float aa_f = 2400.0f / 48000.0f;
    dsps_biquad_gen_lpf_f32(s_aa_coef[0], aa_f, butterworth_q(4, 0));
    dsps_biquad_gen_lpf_f32(s_aa_coef[1], aa_f, butterworth_q(4, 1));

    for (uint8_t b = 0; b < AUDIO_DSP_BASS_BANDS; b++) {
        float lo = bands[b][0];
        float hi = bands[b][1];
        float f0 = sqrtf(lo * hi);
        float q  = cascade_bpf_q(f0, hi - lo, 2);
        dsps_biquad_gen_bpf0db_f32(s_bp_coef[b], f0 / 6000.0f, q);
    }

    memset(s_aa_w, 0, sizeof(s_aa_w));
    memset(s_bp_w, 0, sizeof(s_bp_w));
    memset(s_peaks, 0, sizeof(s_peaks));
}

static void calc_bass_bands(const int32_t *left, const int32_t *right, size_t frames)
{
    static float mono[512];
    static float dec[64];
    static float temp_dec[64];

    const stage_state_t *st = stage_state_get();
    float bass_gain  = map_percent(st->eq_gain, EQ_GAIN_MIN, EQ_GAIN_MAX);
    float bass_decay = map_percent(st->eq_peak_decay, EQ_DECAY_MIN, EQ_DECAY_MAX);

    if (frames == 0 || frames > 512) return;

    const float scale = 0.5f * FULL_SCALE_24BIT_INV;
    for (size_t i = 0; i < frames; i++) {
        mono[i] = ((float)left[i] + (float)right[i]) * scale;
    }

    dsps_biquad_f32(mono, mono, frames, s_aa_coef[0], s_aa_w[0]);
    dsps_biquad_f32(mono, mono, frames, s_aa_coef[1], s_aa_w[1]);

    uint16_t dec_cnt = frames / 8;
    if (dec_cnt == 0) return;

    for (uint16_t i = 0; i < dec_cnt; i++) {
        dec[i] = mono[i * 8];
    }

    for (uint8_t b = 0; b < AUDIO_DSP_BASS_BANDS; b++) {
        dsps_biquad_f32(dec, temp_dec, dec_cnt, s_bp_coef[b], s_bp_w[b][0]);
        dsps_biquad_f32(temp_dec, temp_dec, dec_cnt, s_bp_coef[b], s_bp_w[b][1]);

        float sum_sq = 0.0f;
        dsps_dotprod_f32(temp_dec, temp_dec, &sum_sq, dec_cnt);

        float v = sqrtf(sum_sq / (float)dec_cnt) * bass_gain;
        if (v > 1.0f) v = 1.0f;
        if (v < 0.0f) v = 0.0f;

        float prev = s_peaks[b] * bass_decay;
        s_peaks[b] = (v > prev) ? v : prev;
    }

    portENTER_CRITICAL(&s_dsp_mux);
    memcpy(s_bass_bands, s_peaks, sizeof(s_bass_bands));
    portEXIT_CRITICAL(&s_dsp_mux);

    static TickType_t s_last_log_tick = 0;
    TickType_t now = xTaskGetTickCount();
}

void audio_dsp_process_samples(const int32_t *left, const int32_t *right, size_t frames)
{
    float rms_l = calc_rms_db(left, frames);
    float rms_r = calc_rms_db(right, frames);

    gui_update_dbu(rms_l, rms_r);
    calc_bass_bands(left, right, frames);
}

void get_bass_bands(float out[])
{
    if (out == NULL) return;

    portENTER_CRITICAL(&s_dsp_mux);
    memcpy(out, s_bass_bands, sizeof(s_bass_bands));
    portEXIT_CRITICAL(&s_dsp_mux);
}