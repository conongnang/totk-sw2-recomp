/* (totk) TotK's real-time frame step: the game's clock follows the frames as shown, so it runs at the right speed at
   any frame rate, not only at the whole vsyncs it was made for.

   The method is TotK Recomp's (runtime/frame_rate.c, the patch set realtime; MIT, Copyright (c) 2026 Valiantsin Dzerakh,
   after MacNativeGames games/totk/runtime/game_patches.c, MIT, Copyright (c) 2026 MacNativeGames
   contributors). TotK steps its clock by whole vsyncs: its frame-step producer (Switch 2 main 0x803783c0, the fmul at
   0x80378468) makes s8 = 60 / the controller's frame rate * 0.5 or 1.0, and the controller (0x82c3e114) stores the
   global ratio 60 / rate * 0.5 to 0x83b8c438 (0x82c3dd00). Both are inline data rules of the site table
   (game/sites/sites.toml, totk.frameStep and totk.globalRatio, under TotK's build 6fc84352): out = in * the value
   frame.vsyncs, the frame's real time in 60 Hz vsyncs as a float's bits, which this writes at each present; 0 leaves
   the game's own step.

   The step is the mean of the last 5 present intervals, at most 1/15 s (a slower frame slows the game down, as on the
   console) and at least 1/240 s: a shorter step makes Havok's pre-solve run out of memory or a physics worker crash on
   Switch 1 1.4.3 (TotK Recomp's issues #29, #92, #241; the frame rate cap stops at 240 for TotK too: host/nn_vi.c).
   A gap over 0.25 s (a load) starts the mean again and keeps the last step meanwhile.

   With the step on, host/nn_vi.c's whole_vsync_game no longer holds TotK to whole vsyncs: the frame rate cap row and
   HOS_FPS_MAX apply, and a frame is shown when it is ready, at the cap at most, whatever interval the game's controller
   asks. HOS_TOTK_REALTIME=0: the whole-vsync step and pacing, as before. Game speed Per frame at the cap of 60: the
   game's own step, paced at its interval. */
#include "hos.h"
#include "../game/game.h"
#include <stdlib.h>
#include <string.h>
#ifndef LONGSHOT_ENV_H
#include "../gpu/vk/compat/longshot_env.h"
#endif

/* (the frame's real time in 60 Hz vsyncs as a float's bits, the value frame.vsyncs of the site table that the TotK
   frame-step rules read; 0: the game's own step. Defined in every build, as game-sites declares every value) */
volatile uint32_t hos_frame_vsyncs_bits = 0;

/* (the scale of the equipment-switch cooldown's FLT_EPSILON floor, the value totk.cooldownFloor of the site of that name:
   with a measured step the countdown can stop in (0, FLT_EPSILON], above the floor it is stepped down to, and lock
   equipment changes until a load (TotK Recomp's issue #18). The least float, bits 1, scales the floor to 0, so the
   countdown is stepped while above 0; 0 leaves the game's floor. Set with the real-time step) */
volatile uint32_t hos_totk_cooldown_floor_bits = 0;

enum { STEP_SAMPLES = 5 };
static const double STEP_MAX_S = 1.0 / 15.0, STEP_MIN_S = 1.0 / 240.0, STEP_RESET_S = 0.25;

int hos_totk_realtime(void) {
    static int on = -1;
    if (on < 0) {
        const int placed = hos_game_is_totk() && game_site_placed("totk.frameStep") && game_site_placed("totk.globalRatio");
        on = placed && env_on_or("HOS_TOTK_REALTIME", 1);
        if (on && game_site_placed("totk.cooldownFloor")) __atomic_store_n(&hos_totk_cooldown_floor_bits, 1, __ATOMIC_RELAXED);
        if (hos_game_is_totk())
            hos_log("totk: frame step %s", on ? "real time (the 5-frame mean of the present intervals, 1/240 to 1/15 s): the "
                                                "frame rate cap applies"
                                     : placed ? "whole vsyncs (HOS_TOTK_REALTIME=0): the frame rate stays at 60"
                                              : "whole vsyncs: the site table places no TotK frame-step site in this build");
    }
    return on;
}

/* The step from the present intervals, for one present at `now` (ns): the seconds to step, or 0 to keep the last
   (the first present, or after a gap). The state is the present thread's */
typedef struct {
    int64_t last;
    double samples[STEP_SAMPLES];
    unsigned count, next;
} TotkStep;
static double totk_step_sample(TotkStep *s, int64_t now) {
    const int64_t last = s->last;
    s->last = now;
    if (!last) return 0;
    double dt = (double)(now - last) * 1e-9;
    if (dt > STEP_RESET_S || dt < 0.001) {
        s->count = s->next = 0;
        return 0;
    }
    if (dt > STEP_MAX_S) dt = STEP_MAX_S;
    s->samples[s->next++ % STEP_SAMPLES] = dt;
    if (s->count < STEP_SAMPLES) s->count++;
    double sum = 0;
    for (unsigned i = 0; i < s->count; i++) sum += s->samples[i];
    const double step = sum / s->count;
    return step < STEP_MIN_S ? STEP_MIN_S : step;
}

/* The game presented a frame at `now` (host/nn_vi.c realtime_step, the present's thread), paced at `cap`; per_frame:
   the Insert menu's Game speed is Per frame */
void hos_totk_frame_presented(int64_t now, int cap, int per_frame) {
    if (!hos_totk_realtime()) return;
    static TotkStep st;
    static double step_now;   /* (the step the value holds, seconds; 0: the game's own) */
    static int64_t win_start;
    static double win_game;
    static long long win_frames;
    int hos_fast_forward(void);   /* (host/nn_vi.c: a test run's fast forward) */
    if (hos_fast_forward()) {   /* (a frame's 1/60 s, however fast the frames come) */
        const float one = 1.0f;
        uint32_t bits;
        memcpy(&bits, &one, 4);
        __atomic_store_n(&hos_frame_vsyncs_bits, bits, __ATOMIC_RELAXED);
        step_now = 0;
        st.last = 0, st.count = st.next = 0;
        win_start = 0;
        return;
    }
    if (per_frame && cap == 60) {   /* (the game's own step at its interval: Per frame) */
        __atomic_store_n(&hos_frame_vsyncs_bits, 0, __ATOMIC_RELAXED);
        step_now = 0;
        st.last = 0, st.count = st.next = 0;
        win_start = 0;
        return;
    }
    const double step = totk_step_sample(&st, now);
    if (step > 0) {
        step_now = step;
        const float vsyncs = (float)(step * 60.0);
        uint32_t bits;
        memcpy(&bits, &vsyncs, 4);
        __atomic_store_n(&hos_frame_vsyncs_bits, bits, __ATOMIC_RELAXED);
    }
    /* (every 5 s: the game time stepped against the wall time, 1.000 at the right speed) */
    if (!win_start) {
        win_start = now, win_game = 0, win_frames = 0;
        return;
    }
    win_frames++;
    win_game += step_now > 0 ? step_now : 1.0 / 60.0;
    const double wall = (double)(now - win_start) * 1e-9;
    if (wall >= 5.0) {
        hos_log("totk: %lld frames in %.2f s (%.1f fps, cap %d), %.3f s of game time stepped, speed %.3f, step now 1/%.1f s",
                win_frames, wall, win_frames / wall, cap, win_game, win_game / wall, step_now > 0 ? 1.0 / step_now : 60.0);
        win_start = now, win_game = 0, win_frames = 0;
    }
}

/* (the site totk.bounceTest, f_8046c364 after its ldr s0, [x8, #0x28]) A contact's bounce code scales the bounce by 0.1
   when the time object's +0x28, 30 / (ratio * time scale), is over 100: at a real-time step above 60 the ratio is
   smaller, the value larger, and trampolines bounced too high (TotK Recomp's set bounce, which compares +0x28 times
   +0x38, the ratio, against the Switch 1's 30 fps). Here the value becomes +0x28 * 2 * ratio, 60 / time scale, the value
   the Switch 2 Edition tests at its own 60 fps, at any frame rate; bit for bit the game's at 60. With the game's own
   whole-vsync step (frame.vsyncs 0) nothing changes. A worker's site: reads its time object, writes s0 */
int hos_site_totk_bounce(Ctx *c) {
    if (!__atomic_load_n(&hos_frame_vsyncs_bits, __ATOMIC_RELAXED) || !c->x[8]) return 0;
    float value, ratio;
    memcpy(&value, &c->vreg[0][0], 4);
    memcpy(&ratio, GP(c->x[8] + 0x38), 4);
    if (!(ratio > 0.0f && ratio < 16.0f)) return 0;   /* (not a ratio: the game's value) */
    value *= 2.0f * ratio;
    uint32_t bits;
    memcpy(&bits, &value, 4);
    c->vreg[0][0] = bits, c->vreg[0][1] = 0;   /* (a scalar write clears the rest of the register, as the ldr did) */
    return 0;
}
