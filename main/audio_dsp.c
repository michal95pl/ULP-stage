#include "audio_dsp.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "esp_dsp.h"
#include "gui_manager.h"
#include "stage_state.h"
#include "espnow_manager.h"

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

#define VU_GAIN_DB_MIN 1.0f
#define VU_GAIN_DB_MAX 40.0f
#define VU_DECAY_MIN   0.80f
#define VU_DECAY_MAX   0.99f

static float s_aa_coef[2][5], s_aa_w[2][2];
static float s_bp_coef[AUDIO_DSP_BASS_BANDS][5], s_bp_w[AUDIO_DSP_BASS_BANDS][2][2];
static float s_peaks[AUDIO_DSP_BASS_BANDS];

static float s_bass_bands[AUDIO_DSP_BASS_BANDS];

static portMUX_TYPE s_dsp_mux = portMUX_INITIALIZER_UNLOCKED;

static float s_vu_peaks[2];
static float s_vu_levels[2];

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
        {  24.0f,  48.0f },
        {  48.0f,  72.0f },
        {  72.0f,  98.0f },
        {  98.0f,  124.0f },
        { 124.0f, 150.0f },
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

    memset(s_vu_peaks, 0, sizeof(s_vu_peaks));
    memset(s_vu_levels, 0, sizeof(s_vu_levels));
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
}

static void calc_vu_meter(float rms_l_db, float rms_r_db)
{
    const stage_state_t *st = stage_state_get();
    float vu_gain_db = map_percent(st->vu_gain, VU_GAIN_DB_MIN, VU_GAIN_DB_MAX);
    float vu_decay = map_percent(st->vu_peak_decay, VU_DECAY_MIN, VU_DECAY_MAX);

    const float db_in[2] = { rms_l_db, rms_r_db };

    for (int ch = 0; ch < 2; ch++) {
        float v = 0.0f;
        if (db_in[ch] > DB_MIN) {
            v = (db_in[ch] + vu_gain_db - DB_MIN) / (DB_MAX - DB_MIN);
            if (v > 1.0f) v = 1.0f;
            if (v < 0.0f) v = 0.0f;
        }

        float prev = s_vu_peaks[ch] * vu_decay;
        s_vu_peaks[ch] = (v > prev) ? v : prev;
    }

    portENTER_CRITICAL(&s_dsp_mux);
    s_vu_levels[0] = s_vu_peaks[0];
    s_vu_levels[1] = s_vu_peaks[1];
    portEXIT_CRITICAL(&s_dsp_mux);
}

static inline uint8_t norm_to_u8(float v)
{
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return (uint8_t)(v * 255.0f + 0.5f);
}

static void send_audio_sync(void)
{
    static uint8_t s_div = 0;

    // 3 * 10.67 ms = 32 ms (~31.25 Hz)
    if (++s_div < 3) {
        return;
    }
    s_div = 0;

    const stage_state_t *st = stage_state_get();
    if (!st->synch || !espnow_manager_is_connected()) {
        return;
    }

    uint8_t frame[6 + 7];
    frame[0] = 'S';
    frame[1] = 'A';
    frame[2] = 'D';
    frame[3] = 0x00;
    frame[4] = 0x00;
    frame[5] = 7;

    for (int b = 0; b < AUDIO_DSP_BASS_BANDS; b++) {
        frame[6 + b] = norm_to_u8(s_peaks[b]);
    }
    frame[11] = norm_to_u8(s_vu_peaks[0]);
    frame[12] = norm_to_u8(s_vu_peaks[1]);

    espnow_manager_send_fast(frame, sizeof(frame));
}

void audio_dsp_process_samples(const int32_t *left, const int32_t *right, size_t frames)
{
    float rms_l = calc_rms_db(left, frames);
    float rms_r = calc_rms_db(right, frames);

    gui_update_dbu(rms_l, rms_r);
    calc_vu_meter(rms_l, rms_r);
    calc_bass_bands(left, right, frames);
    send_audio_sync();
}

void get_bass_bands(float out[])
{
    if (out == NULL) return;

    portENTER_CRITICAL(&s_dsp_mux);
    memcpy(out, s_bass_bands, sizeof(s_bass_bands));
    portEXIT_CRITICAL(&s_dsp_mux);
}

void get_vu_levels(float *left, float *right)
{
    portENTER_CRITICAL(&s_dsp_mux);
    *left  = s_vu_levels[0];
    *right = s_vu_levels[1];
    portEXIT_CRITICAL(&s_dsp_mux);
}