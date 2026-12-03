/* The audio renderer's effect DSP that host/nn_audio.c does not do itself: delay, standard reverb, light limiter,
   biquad filter and buffer mixer.

   Each effect's parameters are the renderer's wire layout, the struct the SDK's setters write (Q14 fixed point for the
   delay's and the reverb's gains and times); host/nn_audio.c fills them as the Switch 2 SDK's nn::audio setters do.
   Samples are normalised floats (1.0 is PCM16 full scale, as in nn_audio.c's mixes). No guest memory, no device.

   The DSP is TotK Recomp's (runtime/audio_effects.c, and the light limiter, biquad and buffer mixer of
   runtime/audio_mixer.c), after MacNativeGames' and Ryujinx.Audio's: see audio_effects.c for the notices. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t input[6], output[6]; uint16_t channel_max, channels;
    uint32_t delay_max, delay, sample_rate, in_gain, feedback, out_gain, dry_gain, spread, lowpass;   /* ms, ms, Hz Q14, Q14... */
    uint8_t status;
} AudrenDelayParam;
typedef struct {
    uint8_t input[6], output[6]; uint16_t channel_max, channels;
    int32_t sample_rate, early_mode, early_gain, pre_delay, late_mode, late_gain,   /* kHz Q14; pre_delay ms Q14 */
            decay, hf_decay, coloration, reverb_gain, out_gain, dry_gain;       /* decay s Q14; the rest Q14 */
    uint8_t status;
} AudrenReverbParam;
typedef struct {
    uint8_t input[6], output[6]; uint16_t channel_max, channels;
    int32_t sample_rate, lookahead_max, attack_time, release_time, lookahead;   /* Hz; times in microseconds */
    float attack, release, threshold, input_gain, output_gain;                 /* attack, release: coefficients */
    int32_t delay_min, delay_max;                                              /* the look-ahead delay, samples */
    uint8_t status, statistics_enabled, statistics_reset, processing_mode;
} AudrenLimiterParam;
typedef struct { uint8_t input[6], output[6]; uint32_t padding; float numerator[3], denominator[2]; uint8_t channels, status; uint16_t reserved; } AudrenBiquadEffectV2;
typedef struct { uint8_t input[24], output[24]; float volume[24]; uint32_t count; } AudrenBufferMixParam;
_Static_assert(offsetof(AudrenDelayParam, status) == 52, "delay wire layout");
_Static_assert(offsetof(AudrenReverbParam, status) == 64, "reverb wire layout");
_Static_assert(offsetof(AudrenLimiterParam, status) == 64 && sizeof(AudrenLimiterParam) == 68, "limiter wire layout");
_Static_assert(offsetof(AudrenBiquadEffectV2, status) == 37 && sizeof(AudrenBiquadEffectV2) == 40, "biquad wire layout");
_Static_assert(sizeof(AudrenBufferMixParam) == 148, "buffer-mix wire layout");

/* The effect types, as the renderer numbers them. */
enum { AUDIO_EFFECT_BUFFER_MIX = 1, AUDIO_EFFECT_DELAY = 3, AUDIO_EFFECT_REVERB = 4, AUDIO_EFFECT_BIQUAD = 6,
       AUDIO_EFFECT_LIMITER = 7 };

/* The state of a delay, a standard reverb or a light limiter. create: NULL for parameters it cannot run (a channel
   count other than 1, 2, 4 or 6, a sample rate or a time out of range) or no memory; the caller passes the effect
   through then. update: parameters of the same dimensions (channels, rate, the maximum delay), else the caller
   creates it again. */
typedef struct AudioEffectDsp AudioEffectDsp;
AudioEffectDsp *audio_effect_create(unsigned type, const void *param, unsigned revision);
void audio_effect_free(AudioEffectDsp *s);
void audio_effect_update(AudioEffectDsp *s, const void *param);
/* One frame of `frames` samples. input[c], output[c]: the effect's channels in its own order (the caller maps the
   reverb's 5.1); an output may be its input. */
void audio_effect_process(AudioEffectDsp *s, float *const input[6], float *const output[6], int frames);
/* The light limiter's smallest gain since the last call (1 when it took nothing off), for the trace. */
float audio_effect_limiter_gain_min(AudioEffectDsp *s);

/* The biquad filter effect on `channels` channels: transposed direct form II with an additive denominator, as the
   voice biquads in nn_audio.c; z[c] its history. */
void audio_effect_biquad(const AudrenBiquadEffectV2 *p, float z[6][2], float *const input[6], float *const output[6],
                         int channels, int frames);
/* The buffer mixer: output[i] += input[i] x volume[i] for each of its pairs, one after another. */
void audio_effect_buffer_mix(const AudrenBufferMixParam *p, float *const input[24], float *const output[24], int frames);
