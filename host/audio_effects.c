/* The audio renderer's delay, standard reverb, light limiter, biquad filter and buffer mixer (audio_effects.h).

   Taken from TotK Recomp (github.com/valentderah/totk-pc-recomp at ccc1bf8): runtime/audio_effects.c (delay, standard
   reverb) and the light limiter, biquad and buffer mixer of runtime/audio_mixer.c (mix_limiter, mix_simple_effect).
   Their own notices:
     Copyright (c) 2026 Valiantsin Dzerakh (TotK Recomp)
     Adapted from MacNativeGames games/totk/runtime/audio_effects.c @ b75be8c (MIT, Copyright (c) 2026 MacNativeGames
     contributors). Algorithms from Ryujinx.Audio (MIT, Copyright (c) Ryujinx Team and Contributors).

   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
   documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
   rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
   persons to whom the Software is furnished to do so, subject to the following conditions:
   The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
   Software.
   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
   WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
   COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
   OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

   Changes here: what TotK Recomp stopped the program for (parameters out of range, no memory) makes create return NULL
   and the caller pass the effect through, as the game's parameters come from the game; the light limiter is a DSP
   object like the delay and the reverb, its look-ahead clamped to the delay it allocated; the limiter and the biquad
   read every channel's input before writing an output (an effect may map one channel's output onto another's input);
   the reverb takes the fifth late mode (TotK Recomp stopped on it); a non-finite input counts as silence, and what
   decays below 1e-25 in a feedback line is 0, so a long silence does not leave the lines denormal (slow on x86) or a
   NaN in them for good. The compressor (no SDK call of TotK's adds one) is left out. */
#include "audio_effects.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float *data; unsigned max, count, at; } DelayLine;
struct AudioEffectDsp {
    unsigned type, revision, channels;
    union { AudrenDelayParam delay; AudrenReverbParam reverb; AudrenLimiterParam limiter; } p;
    DelayLine line[10];
    float history[6], direct[4], previous[4], decay_rate;
    unsigned early_time[10], pre_time;
    float early_gain[10];
    float *lim_delay; int lim_max, lim_pos[6];   /* the light limiter: its look-ahead lines, channels x lim_max */
    float detector[6], compression[6], gain_min;
};
static int channel_ok(unsigned n) { return n == 1 || n == 2 || n == 4 || n == 6; }
static float finite_or_0(float x) { return isfinite(x) ? x : 0.0f; }
static float ftz(float x) { return fabsf(x) < 1e-25f ? 0.0f : x; }
static unsigned sample_count(unsigned rate, float ms) { return (unsigned)nearbyintf(rate * ms); }
/* The ring has `count` slots. The reference DelayLine wraps its cursor at CurrentSampleCount-1 while its taps index
   modulo CurrentSampleCount, so once per turn every tap reads a slot that is never written (a one-sample dropout per
   tap, audible as grain). The cursor and the taps share one ring length here; each delay is one sample longer than the
   reference. (TotK Recomp) */
static void line_set(DelayLine *d, unsigned n) { d->count = n < d->max ? n : d->max; d->at = 0; }
static int line_init(DelayLine *d, unsigned rate, float ms) {
    d->max = sample_count(rate, ms);
    d->data = calloc((size_t)d->max + 1, sizeof(float));
    if (!d->data) return 0;
    line_set(d, d->max);
    return 1;
}
static float line_read(const DelayLine *d) { return d->data[d->at]; }
static float line_update(DelayLine *d, float v) {
    float old = line_read(d);
    d->data[d->at++] = ftz(v);
    if (d->at >= d->count) d->at = 0;
    return old;
}
static float line_tap(const DelayLine *d, unsigned sample, int offset) {
    int at = (int)d->at - (int)sample - offset;
    if (d->count) { at %= (int)d->count; if (at < 0) at += (int)d->count; }
    if (at < 0 || (unsigned)at > d->max) return 0.0f;
    return d->data[at];
}
static float gain10(float x) { return x >= 0 ? 1 : x <= -5.3f ? 0 : powf(10, x); }
/* By LateMode: room, hall, plate, cathedral, and the SDK's fifth (its setter takes 0 to 4), which Ryujinx.Audio's
   tables give the hall's times ("max delay"). */
static const float fdn_time[5][4] = {{53.953247f, 79.192566f, 116.238770f, 130.615295f},
                                     {53.953247f, 79.192566f, 116.238770f, 170.615295f},
                                     {5, 10, 5, 10},
                                     {47.03f, 71, 103, 170},
                                     {53.953247f, 79.192566f, 116.238770f, 170.615295f}};
static const float decay_time[5][4] = {{7, 9, 13, 17}, {7, 9, 13, 17}, {1, 1, 1, 1}, {7, 7, 13, 9}, {7, 9, 13, 17}};
/* Early reflections are indexed by EarlyMode. These are Ryujinx.Audio's five tables; its own version reads the first
   row for every mode. (TotK Recomp) */
static const float early_time[5][10] = {
    {0, 3.5f, 2.8f, 3.9f, 2.7f, 13.4f, 7.9f, 8.4f, 9.9f, 12},
    {0, 11.8f, 5.5f, 11.2f, 10.4f, 38.1f, 22.2f, 29.6f, 21.2f, 24.8f},
    {0, 41.5f, 20.5f, 41.3f, 0, 29.5f, 33.8f, 45.2f, 46.8f, 0},
    {33.1f, 43.3f, 22.8f, 37.9f, 14.9f, 35.3f, 17.9f, 34.2f, 0, 43.3f},
    {0}};
static const float early_gain[5][10] = {
    {.70f, .68f, .70f, .68f, .70f, .68f, .70f, .68f, .68f, .68f},
    {.70f, .68f, .70f, .68f, .70f, .68f, .68f, .68f, .68f, .68f},
    {.50f, .70f, .70f, .68f, .50f, .68f, .68f, .70f, .68f, 0},
    {.93f, .92f, .87f, .86f, .94f, .81f, .80f, .77f, .76f, .65f},
    {0}};
static const float pre_time[5] = {12.5f, 40, 50, 50, 0};
static int delay_valid(const AudrenDelayParam *p) {
    unsigned rate = (p->sample_rate >> 14) / 1000;
    return channel_ok(p->channels) && p->channel_max >= p->channels && rate >= 1 && rate <= 192 && p->delay_max <= 20000;
}
static int reverb_valid(const AudrenReverbParam *p) {
    return channel_ok(p->channels) && p->channel_max >= p->channels && p->sample_rate >= 16384 &&
           p->sample_rate <= 192 * 16384 && p->early_mode >= 0 && p->early_mode <= 4 && p->late_mode >= 0 &&
           p->late_mode <= 4 && p->decay > 0 && p->hf_decay > 0 && p->pre_delay >= 0;
}
static int limiter_valid(const AudrenLimiterParam *p) {
    return p->channels >= 1 && p->channels <= 6 && p->delay_max >= 1 && p->delay_max <= 192000 && p->attack >= 0 &&
           p->attack <= 1 && p->release >= 0 && p->release <= 1 && isfinite(p->threshold) && isfinite(p->input_gain) &&
           isfinite(p->output_gain);
}

AudioEffectDsp *audio_effect_create(unsigned type, const void *param, unsigned revision) {
    AudioEffectDsp *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->type = type;
    s->revision = revision;
    s->gain_min = 1;
    int ok = 0;
    if (type == AUDIO_EFFECT_DELAY) {
        AudrenDelayParam p;
        memcpy(&p, param, sizeof p);
        if ((ok = delay_valid(&p))) {
            s->channels = p.channels;
            const unsigned khz = (p.sample_rate >> 14) / 1000;
            for (unsigned c = 0; c < s->channels && ok; c++) {
                ok = line_init(&s->line[c], khz, (float)p.delay_max);
                if (ok) line_set(&s->line[c], sample_count(khz, (float)p.delay));
            }
            s->p.delay = p;
        }
    } else if (type == AUDIO_EFFECT_REVERB) {
        AudrenReverbParam p;
        memcpy(&p, param, sizeof p);
        if ((ok = reverb_valid(&p))) {
            s->channels = p.channels;
            const unsigned khz = (unsigned)p.sample_rate >> 14;
            for (int i = 0; i < 4 && ok; i++)
                ok = line_init(&s->line[i], khz, fdn_time[1][i]) && line_init(&s->line[i + 4], khz, decay_time[1][i]);
            ok = ok && line_init(&s->line[8], khz, revision >= 3 ? 350 : 150) && line_init(&s->line[9], khz, 5);
            if (ok) {
                p.status = 0;
                audio_effect_update(s, &p);
            }
        }
    } else if (type == AUDIO_EFFECT_LIMITER) {
        AudrenLimiterParam p;
        memcpy(&p, param, sizeof p);
        if ((ok = limiter_valid(&p))) {
            s->channels = p.channels;
            s->lim_max = p.delay_max;
            s->lim_delay = calloc((size_t)p.channels * (size_t)p.delay_max, sizeof(float));
            ok = s->lim_delay != NULL;
            for (int c = 0; c < 6; c++) s->compression[c] = 1;
            s->p.limiter = p;
        }
    }
    if (!ok) {
        audio_effect_free(s);
        return NULL;
    }
    return s;
}
void audio_effect_free(AudioEffectDsp *s) {
    if (!s) return;
    for (int i = 0; i < 10; i++) free(s->line[i].data);
    free(s->lim_delay);
    free(s);
}
void audio_effect_update(AudioEffectDsp *s, const void *param) {
    if (s->type == AUDIO_EFFECT_DELAY) {
        AudrenDelayParam p;
        memcpy(&p, param, sizeof p);
        if (!delay_valid(&p) || p.channels != s->channels || p.sample_rate != s->p.delay.sample_rate ||
            p.delay_max != s->p.delay.delay_max) return;   /* (the caller creates it again for those) */
        s->p.delay = p;
    } else if (s->type == AUDIO_EFFECT_REVERB) {
        AudrenReverbParam p;
        memcpy(&p, param, sizeof p);
        if (!reverb_valid(&p) || p.channels != s->channels) return;
        s->p.reverb = p;
        if (p.status >= 2) return;
        const unsigned rate = (unsigned)p.sample_rate >> 14;
        for (int i = 0; i < 10; i++) {
            const unsigned n = sample_count(rate, early_time[p.early_mode][i] + p.pre_delay / 16384.f);
            s->early_time[i] = (n < s->line[8].max ? n : s->line[8].max) + 1;
            s->early_gain[i] = early_gain[p.early_mode][i] * (p.early_gain / 16384.f);
        }
        if (p.channels == 2) { s->early_gain[4] *= .5f; s->early_gain[5] *= .5f; }
        const unsigned n = sample_count(rate, pre_time[p.early_mode] + p.pre_delay / 16384.f);
        s->pre_time = n < s->line[8].max ? n : s->line[8].max;
        const float decay = p.decay / 16384.f, hf = p.hf_decay / 16384.f;
        const float co = cosf((1280.f / rate) * (3.14159265358979323846f / 180));
        s->decay_rate = .6f * (1 - p.coloration / 16384.f);
        for (int i = 0; i < 4; i++) {
            line_set(&s->line[i], sample_count(rate, fdn_time[p.late_mode][i]));
            line_set(&s->line[4 + i], sample_count(rate, decay_time[p.late_mode][i]));
            const float a = -3.f * (s->line[i].count + s->line[i + 4].count), b = a / (decay * rate);
            float c = 0;
            if (hf < .995f) {
                const float e = gain10(((1 / hf - 1) * 2) / 100 * (b / 10)), f = 1 - e, g = 2 - e * 2 * co;
                c = (g - sqrtf(g * g - f * f * 4)) / (f * 2);
            }
            s->direct[i] = gain10(b / 1000) * (1 - c) * .7071f;
            s->previous[i] = c;
            s->history[i] = 0;
        }
    } else if (s->type == AUDIO_EFFECT_LIMITER) {
        AudrenLimiterParam p;
        memcpy(&p, param, sizeof p);
        if (!limiter_valid(&p) || p.channels != s->channels || p.delay_max != s->lim_max) return;
        s->p.limiter = p;
    }
}

static void delay_process(AudioEffectDsp *s, float *const in[6], float *const out[6], int frames) {
    const AudrenDelayParam *p = &s->p.delay;
    const unsigned n = s->channels;
    const float fb = p->feedback / 16384.f, spread = p->spread / 16384.f, base = (1 - spread) * fb * .98f;
    const float cross = spread * fb * .98f / (n >= 4 ? 2 : 1), lp = .95f * (p->lowpass / 16384.f);
    static const int quad[4][2] = {{1, 2}, {0, 3}, {0, 3}, {1, 2}};
    static const int surround[6][2] = {{2, 4}, {2, 5}, {0, 1}, {3, 3}, {0, 5}, {1, 4}};
    for (int k = 0; k < frames; k++) {
        float x[6], d[6], v[6];
        for (unsigned c = 0; c < n; c++) {
            x[c] = finite_or_0(in[c][k]) * 64;
            d[c] = line_read(&s->line[c]);
        }
        for (unsigned c = 0; c < n; c++) {
            float feedback = n == 1 || (n == 6 && c == 3) ? d[c] * fb : d[c] * base;
            if (n == 2) feedback += d[1 - c] * cross;
            else if (n >= 4 && !(n == 6 && c == 3)) {
                const int *q = n == 4 ? quad[c] : surround[c];
                feedback += (d[q[0]] + d[q[1]]) * cross;
            }
            v[c] = x[c] * (p->in_gain / 16384.f) + feedback;
            const float z = ftz(lp * s->history[c] + v[c] * (1 - lp));
            s->history[c] = z;
            line_update(&s->line[c], z);
            out[c][k] = (x[c] * (p->dry_gain / 16384.f) + d[c] * (p->out_gain / 16384.f)) / 64;
        }
    }
}
static void reverb_process(AudioEffectDsp *s, float *const in[6], float *const out[6], int frames) {
    const AudrenReverbParam *p = &s->p.reverb;
    const unsigned n = s->channels;
    static const int mono[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, stereo[10] = {0, 0, 1, 1, 0, 1, 0, 0, 1, 1};
    static const int quad[10] = {0, 0, 1, 1, 0, 1, 2, 2, 3, 3}, surround[10] = {0, 0, 1, 1, 4, 4, 2, 2, 3, 3};
    static const int feedback_stereo[4] = {2, 0, 3, 1}, output_stereo[4] = {0, 0, 1, 1};
    const int *map = n == 1 ? mono : n == 2 ? stereo : n == 4 ? quad : surround;
    for (int k = 0; k < frames; k++) {
        float y[6] = {0}, x[6], fb[4], v[4], sum = 0;
        for (int i = 0; i < 10; i++) {
            const float tap = line_tap(&s->line[8], s->early_time[i], 0) * s->early_gain[i];
            y[map[i]] += tap;
            if (n == 6) y[5] += tap;
        }
        if (n == 6) y[5] *= .2f;
        for (unsigned c = 0; c < n; c++) {
            x[c] = finite_or_0(in[c][k]) * 64;
            sum += x[c] * (p->reverb_gain / 16384.f);
        }
        line_update(&s->line[8], sum);
        unsigned at = s->pre_time;
        if (at >= s->line[8].count) at = s->line[8].count - 1;
        const float late = line_tap(&s->line[8], at, -1) * (p->late_gain / 16384.f);
        for (int i = 0; i < 4; i++) {
            v[i] = ftz(line_read(&s->line[i]) * s->direct[i] + s->history[i] * s->previous[i]);
            s->history[i] = v[i];
        }
        fb[0] = v[2] + v[1];
        fb[1] = -v[0] - v[3];
        fb[2] = v[0] - v[3];
        fb[3] = v[1] - v[2];
        for (int i = 0; i < 4; i++) {
            const float d = line_read(&s->line[4 + i]), z = fb[i] + late - s->decay_rate * d;
            v[i] = line_update(&s->line[4 + i], z) + z * s->decay_rate;
            line_update(&s->line[i], v[i]);
        }
        if (n == 1) for (int i = 0; i < 4; i++) y[0] += v[i];
        else if (n == 2) for (int i = 0; i < 4; i++) y[output_stereo[i]] += v[feedback_stereo[i]];
        else {
            for (int i = 0; i < 4; i++) y[i] += v[i];
            if (n == 6) {
                y[5] += v[3];
                y[4] += line_update(&s->line[9], (v[2] - v[3]) * .5f);
            }
        }
        for (unsigned c = 0; c < n; c++) out[c][k] = (y[c] * (p->out_gain / 16384.f) + x[c] * (p->dry_gain / 16384.f)) / 64;
    }
}
/* Ryujinx's LimiterCommand: a peak detector and a gain follower, each with the attack coefficient while rising and the
   release one while falling, and the input delayed by the look-ahead (delay_min samples) before the gain takes it.
   Its samples are PCM16 units over short.MaxValue: 32768/32767 of ours. */
static void limiter_process(AudioEffectDsp *s, float *const in[6], float *const out[6], int frames) {
    const AudrenLimiterParam *p = &s->p.limiter;
    const int n = (int)s->channels;
    const int look = p->delay_min < 1 ? 1 : p->delay_min > s->lim_max ? s->lim_max : p->delay_min;
    for (int k = 0; k < frames; k++) {
        float x[6];
        for (int c = 0; c < n; c++) x[c] = finite_or_0(in[c][k]) * (32768.f / 32767.f) * p->input_gain;
        for (int c = 0; c < n; c++) {
            const float level = fabsf(x[c]);
            float coeff = level > s->detector[c] ? p->attack : p->release;
            s->detector[c] = ftz(s->detector[c] + coeff * (level - s->detector[c]));
            const float attenuation = s->detector[c] > p->threshold ? p->threshold / s->detector[c] : 1;
            coeff = s->compression[c] > attenuation ? p->attack : p->release;
            s->compression[c] += coeff * (attenuation - s->compression[c]);
            if (s->compression[c] < s->gain_min) s->gain_min = s->compression[c];
            float *slot = &s->lim_delay[c * s->lim_max + s->lim_pos[c]];
            out[c][k] = *slot * s->compression[c] * p->output_gain * (32767.f / 32768.f);
            *slot = x[c];
            if (++s->lim_pos[c] >= look) s->lim_pos[c] = 0;
        }
    }
}
void audio_effect_process(AudioEffectDsp *s, float *const input[6], float *const output[6], int frames) {
    if (s->type == AUDIO_EFFECT_DELAY) delay_process(s, input, output, frames);
    else if (s->type == AUDIO_EFFECT_REVERB) reverb_process(s, input, output, frames);
    else if (s->type == AUDIO_EFFECT_LIMITER) limiter_process(s, input, output, frames);
}
float audio_effect_limiter_gain_min(AudioEffectDsp *s) {
    const float g = s ? s->gain_min : 1.0f;
    if (s) s->gain_min = 1.0f;
    return g;
}

void audio_effect_biquad(const AudrenBiquadEffectV2 *p, float z[6][2], float *const input[6], float *const output[6],
                         int channels, int frames) {
    for (int k = 0; k < frames; k++) {
        float x[6];
        for (int c = 0; c < channels; c++) x[c] = finite_or_0(input[c][k]);
        for (int c = 0; c < channels; c++) {
            const float y = p->numerator[0] * x[c] + z[c][0];
            z[c][0] = ftz(p->numerator[1] * x[c] + p->denominator[0] * y + z[c][1]);
            z[c][1] = ftz(p->numerator[2] * x[c] + p->denominator[1] * y);
            output[c][k] = y;
        }
    }
    for (int c = 0; c < channels; c++)   /* (an unstable filter: its history starts again from silence) */
        if (!isfinite(z[c][0]) || !isfinite(z[c][1])) z[c][0] = z[c][1] = 0;
}
void audio_effect_buffer_mix(const AudrenBufferMixParam *p, float *const input[24], float *const output[24], int frames) {
    const unsigned count = p->count > 24 ? 24 : p->count;
    for (unsigned c = 0; c < count; c++)
        for (int k = 0; k < frames; k++) output[c][k] += ceilf(input[c][k] * 32768 * p->volume[c]) / 32768;
}
