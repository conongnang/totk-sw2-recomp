/* The real effect HLEs and mixer pass (tests/test_audio_effects.py), synthetic mixes and signals. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
typedef struct { uint64_t x[32], vreg[32][2]; } Ctx;
typedef int CRITICAL_SECTION;
static void InitializeCriticalSection(int *lock) { *lock = 0; }
static void EnterCriticalSection(int *lock) { CHECK(!*lock); *lock = 1; }
static void LeaveCriticalSection(int *lock) { CHECK(*lock); *lock = 0; }
static void hos_log(const char *format, ...) { (void)format; }
#define HLE(name) void imp_##name(Ctx *c)
#define ARG(n) (c->x[n])
#define RET(value) (c->x[0] = (uint64_t)(value))
#define GP(value) ((void *)(uintptr_t)(value))
#define G64(value) (*(uint64_t *)GP(value))
#define G32(value) (*(uint32_t *)GP(value))
#include "audio_effects.inc"

#define LIM_ADD imp__ZN2nn5audio15AddLightLimiterEPNS0_19AudioRendererConfigEPNS0_16LightLimiterTypeEPvmPNS0_12FinalMixTypeENS_8TimeSpanEi
#define LIM_ADD_SUB imp__ZN2nn5audio15AddLightLimiterEPNS0_19AudioRendererConfigEPNS0_16LightLimiterTypeEPvmPNS0_10SubMixTypeENS_8TimeSpanEi
#define LIM_REMOVE imp__ZN2nn5audio18RemoveLightLimiterEPNS0_19AudioRendererConfigEPNS0_16LightLimiterTypeEPNS0_12FinalMixTypeE
#define LIM_IO imp__ZN2nn5audio26SetLightLimiterInputOutputEPNS0_16LightLimiterTypeEPKaS4_i
#define LIM_GET_IO imp__ZN2nn5audio26GetLightLimiterInputOutputEPKNS0_16LightLimiterTypeEPaS4_Pii
#define LIM_ATTACK imp__ZN2nn5audio25SetLightLimiterAttackTimeEPNS0_16LightLimiterTypeENS_8TimeSpanE
#define LIM_RELEASE imp__ZN2nn5audio26SetLightLimiterReleaseTimeEPNS0_16LightLimiterTypeENS_8TimeSpanE
#define LIM_LOOK imp__ZN2nn5audio28SetLightLimiterLookAheadTimeEPNS0_16LightLimiterTypeENS_8TimeSpanE
#define LIM_GET_LOOK imp__ZN2nn5audio28GetLightLimiterLookAheadTimeEPKNS0_16LightLimiterTypeE
#define LIM_THRESHOLD imp__ZN2nn5audio24SetLightLimiterThresholdEPNS0_16LightLimiterTypeEf
#define LIM_IN imp__ZN2nn5audio24SetLightLimiterInputGainEPNS0_16LightLimiterTypeEf
#define LIM_OUT imp__ZN2nn5audio25SetLightLimiterOutputGainEPNS0_16LightLimiterTypeEf
#define LIM_ENABLE imp__ZN2nn5audio22SetLightLimiterEnabledEPNS0_16LightLimiterTypeEb
#define LIM_ENABLED imp__ZN2nn5audio21IsLightLimiterEnabledEPKNS0_16LightLimiterTypeE
#define LIM_REMOVABLE imp__ZN2nn5audio23IsLightLimiterRemovableEPKNS0_16LightLimiterTypeE
#define DELAY_ADD imp__ZN2nn5audio8AddDelayEPNS0_19AudioRendererConfigEPNS0_9DelayTypeEPvmPNS0_10SubMixTypeENS_8TimeSpanEi
#define DELAY_IO imp__ZN2nn5audio19SetDelayInputOutputEPNS0_9DelayTypeEPKaS4_i
#define DELAY_TIME imp__ZN2nn5audio12SetDelayTimeEPNS0_9DelayTypeENS_8TimeSpanE
#define DELAY_GET_TIME imp__ZN2nn5audio12GetDelayTimeEPKNS0_9DelayTypeE
#define DELAY_IN imp__ZN2nn5audio14SetDelayInGainEPNS0_9DelayTypeEf
#define DELAY_DRY imp__ZN2nn5audio15SetDelayDryGainEPNS0_9DelayTypeEf
#define REVERB_ADD imp__ZN2nn5audio9AddReverbEPNS0_19AudioRendererConfigEPNS0_10ReverbTypeEPvmPNS0_10SubMixTypeEi
#define REVERB_IO imp__ZN2nn5audio20SetReverbInputOutputEPNS0_10ReverbTypeEPKaS4_i
#define REVERB_GAIN imp__ZN2nn5audio19SetReverbReverbGainEPNS0_10ReverbTypeEf
#define REVERB_LATE imp__ZN2nn5audio17SetReverbLateGainEPNS0_10ReverbTypeEf
#define REVERB_OUT imp__ZN2nn5audio16SetReverbOutGainEPNS0_10ReverbTypeEf
#define REVERB_DRY imp__ZN2nn5audio16SetReverbDryGainEPNS0_10ReverbTypeEf
#define REVERB_DECAY imp__ZN2nn5audio18SetReverbDecayTimeEPNS0_10ReverbTypeENS_8TimeSpanE
#define REVERB_PREDELAY imp__ZN2nn5audio21SetReverbPredelayTimeEPNS0_10ReverbTypeENS_8TimeSpanE
#define REVERB_LATE_MODE imp__ZN2nn5audio17SetReverbLateModeEPNS0_10ReverbTypeENS1_8LateModeE
#define BIQUAD_ADD imp__ZN2nn5audio15AddBiquadFilterEPNS0_19AudioRendererConfigEPNS0_16BiquadFilterTypeEPNS0_10SubMixTypeE
#define BIQUAD_IO imp__ZN2nn5audio26SetBiquadFilterInputOutputEPNS0_16BiquadFilterTypeEPKaS4_i
#define BIQUAD_PARAM imp__ZN2nn5audio24SetBiquadFilterParameterEPNS0_16BiquadFilterTypeERKNS0_22TBiquadFilterParameterIsEE
#define BUFMIX_ADD imp__ZN2nn5audio14AddBufferMixerEPNS0_19AudioRendererConfigEPNS0_15BufferMixerTypeEPNS0_10SubMixTypeE
#define BUFMIX_IO imp__ZN2nn5audio25SetBufferMixerInputOutputEPNS0_15BufferMixerTypeEPKaS4_i
#define BUFMIX_VOLUME imp__ZN2nn5audio20SetBufferMixerVolumeEPNS0_15BufferMixerTypeEif
#define BUFMIX_ENABLE imp__ZN2nn5audio21SetBufferMixerEnabledEPNS0_15BufferMixerTypeEb

static uint64_t final_object, sub_object;
static char work[256];

static uint64_t call(void (*fn)(Ctx *), uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5,
                     uint64_t a6) {
    Ctx c = {0};
    c.x[0] = a0; c.x[1] = a1; c.x[2] = a2; c.x[3] = a3; c.x[4] = a4; c.x[5] = a5; c.x[6] = a6;
    fn(&c);
    return c.x[0];
}
#define CALL1(fn, o) call(fn, (uintptr_t)&(o), 0, 0, 0, 0, 0, 0)
#define CALL2(fn, o, a) call(fn, (uintptr_t)&(o), (uint64_t)(a), 0, 0, 0, 0, 0)
static void call_float(void (*fn)(Ctx *), uint64_t *object, uint64_t a1, float v) {
    Ctx c = {0};
    c.x[0] = (uintptr_t)object; c.x[1] = a1;
    memcpy(&c.vreg[0][0], &v, sizeof v);
    fn(&c);
}
static void io(void (*fn)(Ctx *), uint64_t *object, const int8_t *in, const int8_t *out, int n) {
    call(fn, (uintptr_t)object, (uintptr_t)in, (uintptr_t)out, (uint64_t)n, 0, 0, 0);
}
static void update(void) { au_lock(); commit(); fx_commit(); au_unlock(); }
static void setup(void) {
    memset(mixes, 0, sizeof mixes);
    memset(fxs, 0, sizeof fxs);
    memset(reverbs, 0, sizeof reverbs);
    memset(auxes, 0, sizeof auxes);
    ncmds = 0;
    mixes[0].used = 1, mixes[0].final_mix = 1, mixes[0].buffers = 6, mixes[0].serial = 1;
    mixes[1].used = 1, mixes[1].buffers = 2, mixes[1].serial = 2;
    put_handle((uintptr_t)&final_object, K_MIX, 0);
    put_handle((uintptr_t)&sub_object, K_MIX, 1);
}
static void fill(int mix, int buffer, float v) { for (int i = 0; i < FRAME; i++) mixes[mix].buf[buffer][i] = v; }
static Fx *fx(uint64_t *object) { return &fxs[get_handle((uintptr_t)object, K_FX)]; }

int main(void) {
    static const int8_t in01[2] = {0, 1}, in0[1] = {0}, out1[1] = {1};

    /* ---- the light limiter, on the final mix: the SDK's parameters, the commit, the look-ahead and the gain */
    setup();
    uint64_t lim = 0;
    CHECK(call(LIM_ADD, 0, (uintptr_t)&lim, (uintptr_t)work, sizeof work, (uintptr_t)&final_object, 5000000, 2) == 0 && lim);
    Fx *f = fx(&lim);
    CHECK(f->kind == FX_LIMITER && f->mix == 0 && f->enabled);
    CHECK(f->p.limiter.delay_max == 240 && f->p.limiter.delay_min == 1 && f->p.limiter.lookahead_max == 5000);
    CHECK(f->p.limiter.release == 1.0f && f->p.limiter.attack == 0.0f && f->p.limiter.output_gain == 0.0f);
    io(LIM_IO, &lim, in01, in01, 2);
    CHECK(f->p.limiter.channels == 2 && f->p.limiter.status == 0);
    int8_t got_in[6] = {-1, -1}, got_out[6] = {-1, -1};
    uint32_t got_n = 99;
    call(LIM_GET_IO, (uintptr_t)&lim, (uintptr_t)got_in, (uintptr_t)got_out, (uintptr_t)&got_n, 6, 0, 0);
    CHECK(got_n == 2 && got_in[1] == 1 && got_out[1] == 1);
    CALL2(LIM_ATTACK, lim, 1000000);     /* 1 ms */
    CALL2(LIM_RELEASE, lim, 100000000);  /* 100 ms */
    CHECK(f->p.limiter.attack_time == 1000 && fabsf(f->p.limiter.attack - (1.0f - expf(-1.0f / 48.0f))) < 1e-6f);
    CHECK(f->p.limiter.release_time == 100000 && fabsf(f->p.limiter.release - (1.0f - expf(-1.0f / 4800.0f))) < 1e-7f);
    CALL2(LIM_LOOK, lim, 2000000);       /* 2 ms: 96 samples */
    CHECK(f->p.limiter.delay_min == 96 && CALL1(LIM_GET_LOOK, lim) == 2000000);
    call_float(LIM_THRESHOLD, &lim, 0, 0.5f);
    call_float(LIM_IN, &lim, 0, 1.0f);
    call_float(LIM_OUT, &lim, 0, 1.0f);
    CALL2(LIM_ENABLE, lim, 1);
    CHECK(CALL1(LIM_ENABLED, lim) == 1 && !CALL1(LIM_REMOVABLE, lim));
    fill(0, 0, 1.0f), fill(0, 1, 1.0f);
    effects_frame(0);
    CHECK(mixes[0].buf[0][0] == 1.0f);   /* nothing before the update */
    update();
    CHECK(f->live && f->dsp && f->p.limiter.status == 2);
    fill(0, 0, 1.0f), fill(0, 1, 1.0f);
    effects_frame(0);
    CHECK(mixes[0].buf[0][0] == 0.0f && mixes[0].buf[0][95] == 0.0f && mixes[0].buf[0][96] > 0.0f);   /* look-ahead */
    for (int k = 0; k < 40; k++) fill(0, 0, 1.0f), fill(0, 1, 1.0f), effects_frame(0);
    CHECK(fabsf(mixes[0].buf[0][FRAME - 1] - 0.5f) < 0.01f && fabsf(mixes[0].buf[1][FRAME - 1] - 0.5f) < 0.01f);
    for (int k = 0; k < 400; k++) fill(0, 0, 0.25f), fill(0, 1, 0.25f), effects_frame(0);
    CHECK(fabsf(mixes[0].buf[0][FRAME - 1] - 0.25f) < 0.001f);   /* below the threshold: let through once released */
    CHECK(f->frames == 441);
    char report[512];
    fx_report(report, sizeof report);
    CHECK(strstr(report, "light limiter 0 (mix 0, on, 441 frames, gain min 0.5") != NULL);
    /* a new attack time reaches the running limiter at the next update (its setters leave the status) */
    CALL2(LIM_ATTACK, lim, 2000000);
    update();
    CHECK(fabsf(f->a.limiter.attack - (1.0f - expf(-1.0f / 96.0f))) < 1e-6f);
    /* disabled: passed through, removable; removed: the work buffer back, the handle cleared */
    CALL2(LIM_ENABLE, lim, 0);
    CHECK(!CALL1(LIM_ENABLED, lim) && CALL1(LIM_REMOVABLE, lim));
    update();
    fill(0, 0, 0.8f);
    effects_frame(0);
    CHECK(mixes[0].buf[0][7] == 0.8f);
    CHECK(call(LIM_REMOVE, 0, (uintptr_t)&lim, (uintptr_t)&final_object, 0, 0, 0, 0) == (uintptr_t)work);
    CHECK(lim == 0 && !fxs[0].used);
    /* an object the host gave no handle (an AddLightLimiter it did not see): the final output's limiter, as before */
    uint64_t none = 0;
    call_float(LIM_THRESHOLD, &none, 0, 0.25f);
    CALL2(LIM_ENABLE, none, 1);
    CHECK(lim_threshold == 0.25f && lim_enabled == 1 && CALL1(LIM_ENABLED, none) == 1 && CALL1(LIM_REMOVABLE, none) == 1);
    lim_enabled = 0, lim_threshold = 1.0f;

    /* ---- the delay on a sub mix: an impulse comes back after the delay time */
    setup();
    uint64_t delay = 0;
    CHECK(call(DELAY_ADD, 0, (uintptr_t)&delay, (uintptr_t)work, sizeof work, (uintptr_t)&sub_object, 50000000, 2) == 0);
    f = fx(&delay);
    CHECK(f->p.delay.delay_max == 50 && f->p.delay.out_gain == 16384 && f->p.delay.dry_gain == 16384 &&
          f->p.delay.sample_rate == 48000u << 14 && f->p.delay.in_gain == 0);
    io(DELAY_IO, &delay, in01, in01, 2);
    CALL2(DELAY_TIME, delay, 10000000);
    CHECK(f->p.delay.delay == 10 && CALL1(DELAY_GET_TIME, delay) == 10000000);
    call_float(DELAY_IN, &delay, 0, 1.0f);
    call_float(DELAY_DRY, &delay, 0, 0.0f);
    CHECK(f->p.delay.in_gain == 16384 && f->p.delay.dry_gain == 0 && f->p.delay.status == 0);
    update();
    CHECK(f->dsp);
    float heard[3 * FRAME];
    for (int k = 0; k < 3; k++) {
        fill(1, 0, 0), fill(1, 1, 0);
        if (k == 0) mixes[1].buf[0][0] = 1.0f;
        effects_frame(1);
        memcpy(heard + k * FRAME, mixes[1].buf[0], sizeof mixes[1].buf[0]);
    }
    for (int i = 0; i < 3 * FRAME; i++) CHECK(i == 480 ? fabsf(heard[i] - 1.0f) < 1e-4f : fabsf(heard[i]) < 1e-6f);

    /* ---- the standard reverb: the fifth late mode taken, an impulse rings and dies away, nothing blows up */
    setup();
    uint64_t reverb = 0;
    CHECK(call(REVERB_ADD, 0, (uintptr_t)&reverb, (uintptr_t)work, sizeof work, (uintptr_t)&sub_object, 2, 0) == 0);
    f = fx(&reverb);
    CHECK(f->p.reverb.early_mode == 4 && f->p.reverb.decay == 1638 && f->p.reverb.dry_gain == 16384 &&
          f->p.reverb.sample_rate == 48 << 14);
    io(REVERB_IO, &reverb, in01, in01, 2);
    call_float(REVERB_GAIN, &reverb, 0, 1.0f);
    call_float(REVERB_LATE, &reverb, 0, 1.0f);
    call_float(REVERB_OUT, &reverb, 0, 1.0f);
    call_float(REVERB_DRY, &reverb, 0, 0.0f);
    CALL2(REVERB_DECAY, reverb, 1500000000);   /* 1.5 s */
    CALL2(REVERB_PREDELAY, reverb, 20000000);  /* 20 ms */
    CALL2(REVERB_LATE_MODE, reverb, 4);
    CHECK(f->p.reverb.decay == 24576 && f->p.reverb.pre_delay == 20 * 16384 && f->p.reverb.late_mode == 4);
    update();
    CHECK(f->dsp);
    double early = 0, late = 0, peak = 0;
    for (int k = 0; k < 400; k++) {
        fill(1, 0, 0), fill(1, 1, 0);
        if (k == 0) mixes[1].buf[0][0] = 1.0f;
        effects_frame(1);
        for (int b = 0; b < 2; b++)
            for (int i = 0; i < FRAME; i++) {
                const double x = mixes[1].buf[b][i];
                CHECK(isfinite(x));
                if (fabs(x) > peak) peak = fabs(x);
                if (k < 100) early += x * x;
                else if (k >= 300) late += x * x;
            }
    }
    CHECK(early > 1e-4 && late < early * 0.01 && peak < 2.0);

    /* ---- the biquad filter: its parameter's Q14 coefficients, buffer 0 filtered into buffer 1 */
    setup();
    uint64_t biquad = 0;
    CHECK(call(BIQUAD_ADD, 0, (uintptr_t)&biquad, (uintptr_t)&sub_object, 0, 0, 0, 0) == 0);
    io(BIQUAD_IO, &biquad, in0, out1, 1);
    const struct { uint8_t enable, pad; int16_t numerator[3], denominator[2]; } half = {1, 0, {8192, 0, 0}, {0, 0}};
    call(BIQUAD_PARAM, (uintptr_t)&biquad, (uintptr_t)&half, 0, 0, 0, 0, 0);
    f = fx(&biquad);
    CHECK(f->p.biquad.channels == 1 && f->p.biquad.numerator[0] == 0.5f && f->enabled && f->p.biquad.status == 0);
    update();
    fill(1, 0, 0.8f), fill(1, 1, 0);
    effects_frame(1);
    CHECK(fabsf(mixes[1].buf[1][100] - 0.4f) < 1e-6f && mixes[1].buf[0][100] == 0.8f);

    /* ---- the buffer mixer: buffer 0 x 0.5 added into buffer 1; disabled, it adds nothing */
    setup();
    uint64_t bufmix = 0;
    CHECK(call(BUFMIX_ADD, 0, (uintptr_t)&bufmix, (uintptr_t)&sub_object, 0, 0, 0, 0) == 0);
    io(BUFMIX_IO, &bufmix, in0, out1, 1);
    call_float(BUFMIX_VOLUME, &bufmix, 0, 0.5f);
    update();
    fill(1, 0, 0.5f), fill(1, 1, 0.25f);
    effects_frame(1);
    CHECK(fabsf(mixes[1].buf[1][3] - 0.5f) < 1e-6f);
    CALL2(BUFMIX_ENABLE, bufmix, 0);
    update();
    fill(1, 0, 0.5f), fill(1, 1, 0.25f);
    effects_frame(1);
    CHECK(mixes[1].buf[1][3] == 0.25f);

    /* ---- an effect on a mix the game released goes with it at the next update */
    setup();
    lim = 0;
    CHECK(call(LIM_ADD_SUB, 0, (uintptr_t)&lim, (uintptr_t)work, sizeof work, (uintptr_t)&sub_object, 1000000, 2) == 0);
    const int slot = get_handle((uintptr_t)&lim, K_FX);
    update();
    CHECK(fxs[slot].used);
    mixes[1].used = 0;
    update();
    CHECK(!fxs[slot].used);

    printf("PASS: light limiter, delay, standard reverb, biquad filter and buffer mixer: the SDK's parameters, the update,"
           " their signals, removal and a released mix\n");
    return 0;
}
