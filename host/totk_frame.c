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
   game's own step, paced at its interval.

   Fast-forward (the Gameplay tab's trigger and speed): while the trigger is held the step is the frame's time times the
   speed, still 1/15 s at most, the longest step the game is given at any time: 400 % at 60 fps, 200 % at 30. The frames
   are paced as before, and sounds play at their own speed. */
#include "hos.h"
#include "../game/game.h"
#include "totk_quality.h"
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

/* (fix/realtime2) The least increment of the mesh and pre-actor fades, the value totk.fadeFloor of the sites
   totk.fadeMesh* and totk.fadeActor*: they add trunc(2.1 * the 30 Hz ratio) a frame, 0 above about 63 fps, where a fade
   stops. 1 while the real-time step is on (TotK Recomp's set fade); 0 leaves the game's */
volatile uint32_t hos_totk_fade_floor = 0;

enum { STEP_SAMPLES = 5 };
static const double STEP_MAX_S = 1.0 / 15.0, STEP_MIN_S = 1.0 / 240.0, STEP_RESET_S = 0.25;

int hos_totk_realtime(void) {
    static int on = -1;
    if (on < 0) {
        const int placed = hos_game_is_totk() && game_site_placed("totk.frameStep") && game_site_placed("totk.globalRatio");
        on = placed && env_on_or("HOS_TOTK_REALTIME", 1);
        if (on && game_site_placed("totk.cooldownFloor")) __atomic_store_n(&hos_totk_cooldown_floor_bits, 1, __ATOMIC_RELAXED);
        if (on) __atomic_store_n(&hos_totk_fade_floor, 1, __ATOMIC_RELAXED);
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
    double owed;   /* (fix/realtime2: game time the 1/240 s floor gave ahead of the wall clock, seconds) */
} TotkStep;
static double totk_step_sample(TotkStep *s, int64_t now) {
    const int64_t last = s->last;
    s->last = now;
    if (!last) return 0;
    double dt = (double)(now - last) * 1e-9;
    if (dt > STEP_RESET_S || dt < 0.001) {
        s->count = s->next = 0;
        s->owed = 0;
        return 0;
    }
    if (dt > STEP_MAX_S) dt = STEP_MAX_S;
    s->samples[s->next++ % STEP_SAMPLES] = dt;
    if (s->count < STEP_SAMPLES) s->count++;
    double sum = 0;
    for (unsigned i = 0; i < s->count; i++) sum += s->samples[i];
    double step = sum / s->count;
    /* (fix/realtime2) The floor gives a frame more time than it took when frames come faster than 240 a second for a
       while (a jittery 235 fps at the cap of 240 ran the game 1.3 % fast, run rt2-unc). What it gave ahead is owed and
       taken back from the next steps above the floor, never taking one under it: the game keeps the wall clock's time
       and the floor still holds. At most a quarter second is kept owing */
    if (step < STEP_MIN_S) {
        s->owed += STEP_MIN_S - step;
        if (s->owed > STEP_RESET_S) s->owed = STEP_RESET_S;
        return STEP_MIN_S;
    }
    if (s->owed > 0) {
        const double room = step - STEP_MIN_S, back = room < s->owed ? room : s->owed;
        s->owed -= back, step -= back;
    }
    return step;
}

void totk_peek_log(void);   /* (fix/realtime2: below, a diagnostic) */

/* The game presented a frame at `now` (host/nn_vi.c realtime_step, the present's thread), paced at `cap`; per_frame:
   the Insert menu's Game speed is Per frame; speed: the held fast-forward's percent, 100 normal, read again at each
   present, so letting the trigger go gives the next frame its own time */
void hos_totk_frame_presented(int64_t now, int cap, int per_frame, int speed) {
    (void)hos_totk_quality();   /* (fix/shadowq: the quality rules' values set before the world is made) */
    void hos_totk_shortage_presented(int64_t now);
    hos_totk_shortage_presented(now);
    if (!hos_totk_realtime()) return;
    static TotkStep st;
    static double measured;   /* (the frame's time, seconds, before fast-forward; 0: none yet, the game's own step) */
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
        hos_totk_lightning_step(0);
        measured = step_now = 0;
        st.last = 0, st.count = st.next = 0;
        win_start = 0;
        return;
    }
    {   /* (said for the first changes alone: ZL and ZR are the game's too, pressed all the time) */
        static int was = 100, told;
        if (speed != was && told < 10) {
            told++;
            if (speed > 100) hos_log("totk: fast-forward held: the game steps %d %% of each frame's time, 1/15 s at most", speed);
            else hos_log("totk: fast-forward let go: normal speed");
        }
        was = speed;
    }
    if (per_frame && cap == 60 && speed <= 100) {   /* (the game's own step at its interval: Per frame; fast-forward
                                                       scales the measured one) */
        __atomic_store_n(&hos_frame_vsyncs_bits, 0, __ATOMIC_RELAXED);
        hos_totk_lightning_step(0);
        measured = step_now = 0;
        st.last = 0, st.count = st.next = 0;
        win_start = 0;
        return;
    }
    const double sample = totk_step_sample(&st, now);
    if (sample > 0) measured = sample;
    /* (from the frame's own time at each present, one that gave no sample too: a load's long frames after the trigger
       was let go do not keep the fast step) */
    const double fast = speed > 100 ? measured * speed / 100.0 : measured, step = fast < STEP_MAX_S ? fast : STEP_MAX_S;
    if (sample > 0 || step != step_now) {
        step_now = step;
        const float vsyncs = (float)(step * 60.0);
        uint32_t bits;
        memcpy(&bits, &vsyncs, 4);
        __atomic_store_n(&hos_frame_vsyncs_bits, bits, __ATOMIC_RELAXED);
        hos_totk_lightning_step(vsyncs);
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
        totk_peek_log();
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

/* (the site totk.audioDrain, f_8035d800 at the b after a processed sound command list went back onto the free ring)
   TotK's audio thread wakes once an audio frame (5 ms, host/nn_audio.c's mixer) and takes one queued command list,
   while the game queues one a frame: above 200 frames a second the ring fills, and once 300 updates in a row find it
   full the game's guard switches its sound commands off until it is restarted. The guard starts over only when two
   audio frames fall between two updates, so with the host's mixer, which keeps time by its own 5 ms timer, it fired
   at a cap of 240: silent from the first minute on, where a cap of 60 kept it (runs audio60 and audio240,
   docs/totk/progress.md). TotK Recomp's set audiodrain (MIT, as above): the thread goes back to its check of the ring after
   each list, x8 the engine ([x19]) as the check wants, so it drains every queued list each audio frame; with one list
   queued it goes on as before. HOS_TOTK_AUDIO_DRAIN=0: the game's code as shipped. A worker's site */
int hos_site_totk_audio_drain(Ctx *c) {
    static int on = -1;
    if (on < 0) {
        on = hos_game_is_totk() && env_on_or("HOS_TOTK_AUDIO_DRAIN", 1);
        if (hos_game_is_totk())
            hos_log("totk: the audio thread drains %s", on ? "every queued sound command list each audio frame"
                                                           : "one sound command list each audio frame (HOS_TOTK_AUDIO_DRAIN=0)");
    }
    if (!on || !c->x[19]) return 0;
    uint64_t engine = 0;
    memcpy(&engine, GP(c->x[19]), 8);
    if (!engine) return 0;
    c->x[8] = engine;
    return 1;
}

/* ---- fix/realtime2 ---- */

/* (fix/realtime2, HOS_TOTK_PEEK=1, diagnostic) The game's clocks every 5 s: the frame-rate object [0x83c45728] (+0 the
   30 Hz ratio times the time scale that the climb controller reads; +0x10, +0x168 and +0x1c0, whose product is the
   hair-and-cloth clock's factor) and the time object [[0x83ac2c78]]+0xc8 (+0x28 30 / (ratio * time scale), +0x38 the
   ratio), so a run says which of them follow the frame. Build 6fc84352's addresses: only with the TotK gate */
void totk_peek_log(void) {
    static int on = -1;
    if (on < 0) on = hos_game_is_totk() && env_on_or("HOS_TOTK_PEEK", 0);
    if (!on) return;
    uint64_t vfr = 0, tm = 0;
    memcpy(&vfr, GP(0x83c45728), 8);
    uint64_t got = 0;
    memcpy(&got, GP(0x83ac2c78), 8);
    if (got) memcpy(&tm, GP(got), 8);
    if (tm) memcpy(&tm, GP(tm + 0xc8), 8);
    float v[8] = {0}, t[2] = {0};
    static const unsigned offs[8] = {0x0, 0x4, 0x8, 0xc, 0x10, 0x14, 0x168, 0x1c0};
    if (vfr)
        for (int i = 0; i < 8; i++) memcpy(&v[i], GP(vfr + offs[i]), 4);
    if (tm) memcpy(&t[0], GP(tm + 0x28), 4), memcpy(&t[1], GP(tm + 0x38), 4);
    hos_log("totk: peek vfr %llx: +0 %.4f +4 %.4f +8 %.4f +c %.4f +10 %.4f +14 %.4f +168 %.4f +1c0 %.4f; time %llx: +28 "
            "%.3f +38 %.4f", (unsigned long long)vfr, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
            (unsigned long long)tm, t[0], t[1]);
}

/* (the site totk.climbFactor, f_81ff8e70 after its fcsel s0, s0, s2, mi) The climb controller's velocity step, shared
   by wall and ladder climbing, climb jumps and climb-overs, multiplies the requested velocity by a factor that makes up
   for a movement loss growing with the frame rate: below r = 1 (s8, the frame-rate object's +0: the 30 Hz ratio times
   the time scale) 1.272 + 1.189 (1 - r) clamped to [1, 2], Nintendo's fit for 30 and 60 fps. Flat at 2 from about
   77 fps, it left Link climbing at 63 % of his speed at 120 fps and 34 % at 240. TotK Recomp's set climb (Switch 1 1.4.3
   main+0x1f497f4; MIT, Copyright (c) 2026 Valiantsin Dzerakh), the same code: the factor becomes at least
   g(u) = 0.66265 / u + 0.4982 + 0.0848 u - 16 max(u - 0.5, 0), at most 8, with u = max(the frame's own 30 Hz ratio, r),
   fitted to the replayed ladder climb at 120 and 240 fps. g is under the shipping factor for u >= 0.5, so 60 fps and
   slower keep it bit for bit, and slow motion at 60 (r small, the frame's ratio 0.5) keeps it too. Only while the
   real-time step is on (frame.vsyncs not 0). A worker's site: reads s8, writes s0 */
int hos_site_totk_climb(Ctx *c) {
    const uint32_t bits = __atomic_load_n(&hos_frame_vsyncs_bits, __ATOMIC_RELAXED);
    if (!bits) return 0;
    float vsyncs, r, factor;
    memcpy(&vsyncs, &bits, 4);
    memcpy(&r, &c->vreg[8][0], 4);
    memcpy(&factor, &c->vreg[0][0], 4);
    float u = vsyncs * 0.5f;
    if (r > u) u = r;
    if (!(u > 0.0f && u < 16.0f)) return 0;   /* (not a ratio: the game's factor) */
    const float over = u > 0.5f ? u - 0.5f : 0.0f;
    float g = 0.66265f / u + 0.4982f + 0.0848f * u - 16.0f * over;
    if (g > 8.0f) g = 8.0f;
    {   /* (HOS_TOTK_PEEK=1: once a second while climbing, what the site saw and gave) */
        static int peek = -1;
        static int64_t told;
        if (peek < 0) peek = env_on_or("HOS_TOTK_PEEK", 0);
        const int64_t now = hos_now_ns();
        if (peek && now - told > 1000000000LL) {
            told = now;
            hos_log("totk: climb factor: r %.4f, the frame's ratio %.4f, the game's factor %.4f, the fit %.4f", r,
                    vsyncs * 0.5f, factor, g);
        }
    }
    if (!(g > factor)) return 0;
    uint32_t out;
    memcpy(&out, &g, 4);
    c->vreg[0][0] = out, c->vreg[0][1] = 0;   /* (a scalar write clears the rest of the register, as the fcsel did) */
    return 0;
}

/* ---- fix/gameplay60 ---- */

/* The Tenbez Shrine launchers' factor at the frame's 30 Hz ratio r: TotK Recomp's 1 + 0.065 (1 - r)^2, r clamped to
   [0, 1], fitted on the Switch 1 so the ball's apex stays 6.2-6.35 from 45 to 144 fps (1 at 30, 1.016 at 60, 1.037 at
   120) */
static float totk_shutter_fit(float r) {
    if (!(r > 0.0f)) r = 0.0f;
    if (r > 1.0f) r = 1.0f;
    return 1.0f + 0.065f * (1.0f - r) * (1.0f - r);
}

/* (the site totk.shutterSpeed, f_826cd03c after its ldr s0, [x8, w0, uxtw #2]) The AINB node
   QueryBlackboardGetF32FromActorForOunce reads an actor's blackboard float: with its input shouldUseOunceKey (+0x58, a
   pointer to the flag byte) set it reads BlackboardKeyForOunce's key (+0x40) instead of the base key (+0x20). The
   Tenbez Shrine's ball launchers set it and carry SpeedForOunce = 1.01, a speed Nintendo tuned for the Switch 2
   Edition's 60 fps: above 60 the ball lands short, on the rim of the receiving launcher (TotK Recomp's set shutter,
   Switch 1 1.4.3 main+0x25e55d0, whose build of the node ignores the pair; MIT, Copyright (c) 2026 Valiantsin
   Dzerakh). Above 60 (the real-time step's frame under one vsync) the value is multiplied by fit(r) / fit(0.5), r the
   frame's 30 Hz ratio: the launch TotK Recomp's fit gives at that frame rate, over the one it gives at 60, where the
   Switch 2 Edition is right as shipped (1.020 at 120, 1.012 at 90). At 60 and slower, with the step off or the flag
   clear (every other user of the node), the game's value. HOS_TOTK_SHUTTER=0: the game's value always. A worker's site:
   reads x19 (the node) and the frame step, writes s0 */
int hos_site_totk_shutter(Ctx *c) {
    static int on = -1;
    if (on < 0) on = hos_game_is_totk() && env_on_or("HOS_TOTK_SHUTTER", 1);
    if (!on || !c->x[19]) return 0;
    uint64_t flag_at = 0;
    memcpy(&flag_at, GP(c->x[19] + 0x58), 8);
    if (!flag_at || !*(const uint8_t *)GP(flag_at)) return 0;   /* (the base key's value: not a launcher's) */
    const uint32_t bits = __atomic_load_n(&hos_frame_vsyncs_bits, __ATOMIC_RELAXED);
    float vsyncs = 0.0f, value;
    memcpy(&vsyncs, &bits, 4);
    memcpy(&value, &c->vreg[0][0], 4);
    const int faster = bits && vsyncs > 0.0f && vsyncs < 1.0f;
    const float scale = faster ? totk_shutter_fit(vsyncs * 0.5f) / totk_shutter_fit(0.5f) : 1.0f;
    {   /* (once, the first time a launcher's value is read: that the site is reached, and what it gave) */
        static int said;
        if (!__atomic_exchange_n(&said, 1, __ATOMIC_RELAXED))
            hos_log("totk: a Tenbez launcher read its 60 fps speed (SpeedForOunce) %.4f, the frame %.3f vsyncs: x%.4f",
                    value, vsyncs, scale);
    }
    if (!faster) return 0;
    value *= scale;
    uint32_t out;
    memcpy(&out, &value, 4);
    c->vreg[0][0] = out, c->vreg[0][1] = 0;   /* (a scalar write clears the rest of the register, as the ldr did) */
    return 0;
}

/* ---- fix/ports ---- */

/* (the site totk.spurChime, f_82212bc4+0x2c0, a jump before `ldr x0, [x8, #0x18]`) The horse gauge starts the Recover
   animation of a spur that is back (Play(1.0, 0)) on every update until its last frame, and each start sends the
   animation's integer frame to the HUD's sound link, where frame 0 plays the recovery chime: at more than 30 fps the
   frame stays under 1 for several updates and the chime starts that many times (2 at 60 fps, 4 at 120). Non-zero, the
   jump past the call, while the animation's frame (s9) is under its speed (+0x50): the speed is 0 after a reset and 1
   once started, so the first start runs, the repeats under frame 1 do not, and those from frame 1 on run as before.
   Each spur has its own animation: two that recover at once still chime once each. TotK Recomp's set spurchime (Switch 1
   1.4.3 main+0x215028c; MIT, Copyright (c) 2026 Valiantsin Dzerakh). HOS_TOTK_SPUR_CHIME=0: the game's starts. A
   worker's site: reads x8 (the spur's icon) and s9 */
int hos_site_totk_spur_chime(Ctx *c) {
    static int on = -1;
    if (on < 0) on = hos_game_is_totk() && env_on_or("HOS_TOTK_SPUR_CHIME", 1);
    if (!on || !c->x[8]) return 0;
    uint64_t animation = 0;
    memcpy(&animation, GP(c->x[8] + 0x18), 8);
    if (!animation) return 0;
    float frame, speed;
    memcpy(&frame, &c->vreg[9][0], 4);
    memcpy(&speed, GP(animation + 0x50), 4);
    return frame < speed;
}
