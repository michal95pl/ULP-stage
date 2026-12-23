#pragma once

#include <stddef.h>
#include <stdint.h>

/**
 * @brief Processes a chunk of stereo 24-bit PCM audio samples.
 *
 * Computes per-channel RMS levels in dBFS to update the GUI VU meters,
 * then downmixes to mono, applies anti-aliasing and 8x decimation,
 * and updates the 5-band bass energy levels.
 *
 * @param[in] left    Pointer to left channel 24-bit signed samples (right-aligned in int32_t).
 * @param[in] right   Pointer to right channel 24-bit signed samples (right-aligned in int32_t).
 * @param[in] frames  Number of stereo frames in the chunk. Valid range: [8, 512] (default: 512).
 */
void audio_dsp_process_samples(const int32_t *left, const int32_t *right, size_t frames);

/**
 * @brief Sets the output gain multiplier for the 5-band bass engine.
 *
 * Scales the calculated RMS energy of each bass band before clamping to [0.0, 1.0].
 * Values outside the valid range are automatically clamped.
 *
 * @param[in] gain  Bass sensitivity multiplier. Valid range: [0.0f, 100.0f] (default: 12.0f).
 */
void audio_dsp_set_bass_gain(float gain);

/**
 * @brief Sets the per-chunk peak decay factor for the bass bands.
 *
 * Controls how smoothly the bass levels fall off after an impulse
 * (higher values produce a slower decay). Values outside the valid range
 * are automatically clamped to prevent filter runaway or negative levels.
 *
 * @param[in] decay  Multiplicative decay coefficient per chunk. Valid range: [0.0f, 0.999f] (default: 0.95f).
 */
void audio_dsp_set_bass_peak_decay(float decay);

void get_bass_bands(float out[]);

void get_vu_levels(float *left, float *right);

void audio_dsp_init(void);