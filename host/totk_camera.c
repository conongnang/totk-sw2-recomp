/* (totk) TotK's direct mouse camera: with the Insert menu's Mouse camera on Native, the captured mouse turns TotK's own
   camera angles, a fixed number of degrees a count, with no dead zone, no response curve, no acceleration and no
   smoothing, in place of the mouse as the right stick (nn_hid.c's mouse_stick, which stays the path of As the stick).

   The method is TotK Recomp's (runtime/mouse_direct.c, the patch set mouse_direct; MIT, Copyright (c) 2026 Valiantsin
   Dzerakh), its Switch 1 1.4.3 sites found again in the Switch 2 main by their code (game/sites/sites.toml, the TotK
   sites totk.camera*, totk.orbit*, totk.aim*; docs/totk/branch-camera.md lists each with its 1.4.3 counterpart):

   - The camera controller's input update (f_808fd6c4; 1.4.3 main+0x874c1c) turns the stick into a radial dead zone,
     clamps it to the unit circle and applies StickExponent, then stores x and y at input +0x420 / +0x424
     (totk.cameraInput, before that store). The mouse enters there, after all three, as a linear stick value scaled by
     the frame ratio, so every camera that turns by the stick turns by the mouse in proportion to its counts. That is
     also where a step's sample is taken: the pad's own value and the mouse's turn in degrees. The update's activity
     flags (+0x418, totk.cameraActivity) count a mouse step as input even below the game's 10 % threshold.
   - The free orbit, the field camera (f_803551d8; 1.4.3 main+0x18e444), squares its vertical input and filters its
     speed. Its entry (totk.orbitBegin) takes the mouse's part out of the stick again, and at its final spherical angles
     (totk.orbitAngles, sp + 0x34 pitch and + 0x38 yaw, before their load for the eye's position) the mouse's degrees
     are added, and its persistent pitch (+0x108, less its vertical offset (1 - +0x88) * +0x10c) and yaw (+0x120) move
     with them. The game's following, collision and focus still run; while the mouse holds the pitch it is rewritten
     each step, as the follow would otherwise ease it back.
   - The aiming camera (the bow, throwing; f_8248eca0, 1.4.3 main+0x23be978) turns by the stick times its speeds and a
     curve, added to a base angle: the stick's load (totk.aimStickX, totk.aimStickY) gets the pad's part only, the
     base's load (totk.aimYaw, totk.aimPitch) the mouse's degrees. The Purah Pad camera (f_82492adc, 1.4.3
     main+0x23c26c8) and the ability camera (Ultrahand, Fuse, Ascend, Recall; f_824a3770, 1.4.3 main+0x23d2d40) the same way
     (totk.finder*, totk.ability*); the ability camera's offset mode (Recall's cursor) keeps the mouse as its stick. Its angle = base - turn: the mouse's degrees keep the sign the free
     orbit's have, as every camera of TotK Recomp's list turns by -K x and -K y.

   0.08 degrees a count at sensitivity 1 on every path (TotK Recomp's rate, about 14 cm a turn at 800 DPI), times the
   menu's Mouse sensitivity (- and =). The game's own camera inversion turns the stick around, not the mouse; the menu's
   Invert mouse horizontal and vertical are the mouse's. The camera takes the mouse only while its input update ran in
   the last 150 ms and did not block input (+bit 0 of its flags: a menu, a cutscene); otherwise, and while L holds the
   ability wheel, the mouse is the right stick as in As the stick (hos_totk_mouse_native, nn_hid.c). */
#include "hos.h"
#include "game_host.h"
#include "../game/game.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "game_settings.h"
#ifndef LONGSHOT_ENV_H   /* (env_on: the switches' one rule) */
#include "../gpu/vk/compat/longshot_env.h"
#endif

int hos_mouse_take(int32_t *dx, int32_t *dy);         /* display.c */
void hos_mouse_give_back(int32_t dx, int32_t dy);     /* display.c */
int hos_totk_camera_trace(void);

#define DEG_PER_COUNT 0.08f
/* (the stick turns yaw 70 * x / 30 degrees a step at the 30 Hz frame ratio: a stick value of STICK_PER_COUNT a count
   turns yaw DEG_PER_COUNT in the cameras still on the stick; pitch turns 51 a unit of y against yaw's 70) */
#define STICK_PER_COUNT (DEG_PER_COUNT * 30.0f / 70.0f)
#define PITCH_GAIN (70.0f / 51.0f)
#define LIVE_NS 150000000LL

extern volatile uint32_t hos_frame_vsyncs_bits;   /* (totk_frame.c: the frame in 60 Hz vsyncs, 0 the game's own step) */

/* ---- the sample of one camera input step ---- */
typedef struct {
    uint64_t object, generation;
    int64_t when;
    float pad[2];     /* (the pad's own processed stick, after the game's inversion: what the update stored without the mouse) */
    float angle[2];   /* (the mouse's turn in degrees: yaw, pitch, in the cameras' own sense) */
    int accept;       /* (the update took input: its flags' bit 0 clear) */
} Sample;

static volatile int lock_word;
static void lock(void) { while (__atomic_exchange_n(&lock_word, 1, __ATOMIC_ACQUIRE)) {} }
static void unlock(void) { __atomic_store_n(&lock_word, 0, __ATOMIC_RELEASE); }

static Sample sample;
static volatile int64_t last_input_ns;   /* (the camera input update last ran, accepting input) */
static volatile int last_accept;

static float fget(uint64_t at) { float f; memcpy(&f, GP(at), 4); return f; }
static void fput(uint64_t at, float f) { hos_guest_copy(at, &f, 4); }   /* (the write, then its mark) */
static float sreg(const Ctx *c, int n) { float f; uint32_t b = (uint32_t)c->vreg[n][0]; memcpy(&f, &b, 4); return f; }
static void sreg_set(Ctx *c, int n, float f) { uint32_t b; memcpy(&b, &f, 4); c->vreg[n][0] = b, c->vreg[n][1] = 0; }
static float wrap_degrees(float a) { return remainderf(a, 360.0f); }

static Sample sample_read(void) {
    lock();
    Sample m = sample;
    unlock();
    return m;
}

/* Whether the menu's Mouse camera is Native and this build places the camera's sites */
int hos_totk_camera_native(void) {
    static int placed = -1;
    if (placed < 0) placed = hos_game_is_totk() && game_site_placed("totk.cameraInput") && game_site_placed("totk.orbitBegin");
    return placed && HOS_SETTING(mouse_camera, 0) == 1;
}

/* nn_hid.c, with each read of the controller while Native is on in TotK: 1 the camera takes the mouse's motion (left
   for the camera input hook), 0 the mouse is not captured, -1 the right stick takes it (the camera's input update has
   not run for 150 ms or blocks input, or the ability wheel is open: `wheel`) */
int hos_totk_mouse_native(int wheel) {
    static int said;
    if (!said) said = 1, hos_log("mouse native: TotK's camera turns by the mouse directly (%.2f degrees a count at sensitivity 1)",
                                 DEG_PER_COUNT);
    if (wheel || !last_accept || hos_now_ns() - last_input_ns >= LIVE_NS) return -1;
    int32_t dx, dy;
    const int captured = hos_mouse_take(&dx, &dy);   /* (only to know the capture: the motion is the camera's) */
    if (dx || dy) hos_mouse_give_back(dx, dy);
    return captured ? 1 : 0;
}

/* The game's 30 Hz frame ratio the stick's turn is multiplied by: the real-time step's, else a 60 fps frame's */
static float frame_ratio(void) {
    const uint32_t bits = __atomic_load_n(&hos_frame_vsyncs_bits, __ATOMIC_RELAXED);
    float vsyncs;
    memcpy(&vsyncs, &bits, 4);
    return bits && vsyncs > 0.01f && vsyncs < 16.0f ? vsyncs * 0.5f : 0.5f;
}

/* The mouse's counts as the turn in degrees (yaw, pitch) and the stick's linear share (x, y), pre-inverted against the
   game's own inversion (flags bits 1, 2) so that only the menu's Invert mouse rows turn the mouse around. Pure: tested
   by tests/test_totk_camera.py */
void hos_totk_mouse_turn(int32_t dx, int32_t dy, float sens, float ratio, uint32_t flags, int invert_x, int invert_y,
                         float angle[2], float stick[2]) {
    if (invert_x) dx = -dx;
    if (invert_y) dy = -dy;
    const float gx = flags & 2 ? -1.0f : 1.0f, gy = flags & 4 ? -1.0f : 1.0f;
    angle[0] = -(float)dx * DEG_PER_COUNT * sens * gx;
    angle[1] = (float)dy * DEG_PER_COUNT * sens * gy;
    const float k = ratio > 0 ? STICK_PER_COUNT * sens / ratio : 0;
    stick[0] = (float)dx * k * gx;
    stick[1] = -(float)dy * k * PITCH_GAIN * gy;
}

/* (totk.cameraInput, before f_808fd6c4's str s9, [x20, #0x420]) the processed stick x in s9, y in s10, the input object
   in x20, its flags in w21 (bit 0 input blocked, bit 1 invert x, bit 2 invert y) */
static _Thread_local uint64_t moved_object;   /* (this step's mouse moved for this input object: totk.cameraActivity) */
int hos_site_totk_camera_input(Ctx *c) {
    const uint32_t flags = (uint32_t)c->x[21];
    const uint64_t object = c->x[20];
    const int accept = !(flags & 1);
    const int64_t now = hos_now_ns();
    moved_object = 0;
    Sample next = {.object = object, .when = now, .accept = accept};
    float x = sreg(c, 9), y = sreg(c, 10);
    next.pad[0] = flags & 2 ? -x : x;
    next.pad[1] = flags & 4 ? -y : y;
    if (hos_totk_camera_native()) {
        __atomic_store_n(&last_accept, accept, __ATOMIC_RELAXED);
        __atomic_store_n(&last_input_ns, now, __ATOMIC_RELEASE);
        int32_t dx = 0, dy = 0;
        if (accept) hos_mouse_cam_take(&dx, &dy);
        if (dx || dy) {
            float stick[2];
            hos_totk_mouse_turn(dx, dy, (float)hos_mouse_sensitivity(), frame_ratio(), flags,
                                HOS_SETTING(invert_mouse_horizontal, 0), HOS_SETTING(invert_mouse_vertical, 0), next.angle,
                                stick);
            sreg_set(c, 9, x + stick[0]);
            sreg_set(c, 10, y + stick[1]);
            moved_object = object;
            if (hos_totk_camera_trace()) hos_log("camera trace: input took dx %d dy %d counts (sensitivity %.2f, ratio %.3f)", dx, dy,
                                                 hos_mouse_sensitivity(), frame_ratio());
            static int said;
            if (!said) said = 1, hos_log("mouse: TotK's camera input takes the mouse after the stick's dead zone, clamp and exponent");
        }
    }
    lock();
    next.generation = sample.generation + 1;
    sample = next;
    unlock();
    return 0;
}

/* (totk.cameraActivity, before f_808fd6c4's ldp d9, d8 ahead of its last str w8, [x20, #0x418]) w8 holds the flags then:
   bit 0 raw input, bit 4 any input, bits 3 and 5 processed input below the 10 % threshold. A step the mouse moved in is
   input, however small */
int hos_site_totk_camera_activity(Ctx *c) {
    if (moved_object && moved_object == c->x[20]) {
        c->x[8] = (uint32_t)((((uint32_t)c->x[8]) | 0x11u) & ~0x28u);
        moved_object = 0;
    }
    return 0;
}

/* ---- the free orbit ---- */
typedef struct {
    uint64_t object, input, generation;
    int64_t seen;
    float pitch;
    int hold_pitch, resume;
} Orbit;
static Orbit orbits[16];   /* (cameras can coexist while the game blends their outputs; lock) */

static Orbit *orbit_track(uint64_t object) {
    int oldest = 0;
    for (int i = 0; i < 16; i++) {
        if (orbits[i].object == object) return &orbits[i];
        if (orbits[i].seen < orbits[oldest].seen) oldest = i;
    }
    orbits[oldest] = (Orbit){.object = object};
    return &orbits[oldest];
}

/* The orbit's vertical offset its output adds to the filtered pitch at +0x108 */
static float orbit_pitch_offset(uint64_t object) { return (1 - fget(object + 0x88)) * fget(object + 0x10c); }

static _Thread_local struct { uint64_t object; Sample mouse; } orbit_step;

/* (totk.orbitBegin, the entry of f_803551d8, the orbit in x0, its input object at +0x20) */
int hos_site_totk_orbit_begin(Ctx *c) {
    const uint64_t object = c->x[0];
    orbit_step.object = 0;
    if (!object) return 0;
    if (!hos_totk_camera_native()) {
        lock();
        Orbit *t = orbit_track(object);
        t->hold_pitch = t->resume = 0;
        unlock();
        return 0;
    }
    const Sample m = sample_read();
    uint64_t input;
    memcpy(&input, GP(object + 0x20), 8);
    if (!input || m.object != input || !m.accept) return 0;
    const int moved = m.angle[0] != 0 || m.angle[1] != 0;
    uint64_t held;
    memcpy(&held, GP(input + 0x148), 8);
    const uint8_t override = *(const uint8_t *)GP(input + 0x15c);
    const int64_t now = hos_now_ns();
    lock();
    Orbit *t = orbit_track(object);
    if (t->input != input) t->hold_pitch = t->resume = 0;
    /* A pad's vertical input gives the pitch back to the game. The game's lock-on or override (aiming) drives the camera
       itself: the mouse lets go, and once that ends (or after 100 ms without a step) settles on the pitch it has */
    if (m.pad[1] != 0) t->hold_pitch = t->resume = 0;
    else if ((held & 0x20) || (override & 0x40)) {
        if (t->hold_pitch) t->hold_pitch = 0, t->resume = 1;
    } else if (t->resume || (t->hold_pitch && now - t->seen > 100000000LL)) {
        t->pitch = wrap_degrees(fget(object + 0x108) + orbit_pitch_offset(object));
        t->hold_pitch = 1, t->resume = 0;
    }
    t->seen = now;
    const int take = moved || t->hold_pitch;
    if (take) t->input = input;
    unlock();
    if (moved) {   /* (the mouse's part of this step's stick goes to the final angles instead) */
        fput(input + 0x420, m.pad[0]);
        fput(input + 0x424, m.pad[1]);
    }
    if (take) orbit_step.object = object, orbit_step.mouse = m;
    return 0;
}

/* (totk.orbitAngles, before f_803551d8's ldr s12, [sp, #0x34]: the final pitch at sp + 0x34, yaw at sp + 0x38, the
   orbit in x20) */
int hos_site_totk_orbit_angles(Ctx *c) {
    const uint64_t object = c->x[20];
    if (!object || orbit_step.object != object) return 0;
    orbit_step.object = 0;
    const uint64_t pitch_at = c->x[31] + 0x34, yaw_at = c->x[31] + 0x38;
    float yaw_delta = orbit_step.mouse.angle[0], pitch_delta = orbit_step.mouse.angle[1];
    lock();
    Orbit *t = orbit_track(object);
    /* (a sample turns the camera once, and only while fresh) */
    if (hos_now_ns() - orbit_step.mouse.when >= LIVE_NS || t->generation == orbit_step.mouse.generation)
        yaw_delta = pitch_delta = 0;
    t->generation = orbit_step.mouse.generation;
    const float pitch_was = fget(pitch_at), yaw_was = fget(yaw_at);
    if (t->hold_pitch || yaw_delta || pitch_delta) {
        const float pitch = pitch_was, yaw = yaw_was;
        float low = fget(object + 0xf8), high = fget(object + 0xfc);
        if (!isfinite(low) || !isfinite(high) || low >= high) low = -89.9f, high = 89.9f;
        low = fmaxf(-89.9f, low), high = fminf(89.9f, high);
        /* (the game can recompute its pitch after the entry: following, a mode change, a filter. The mouse integrates
           from its own last pitch and corrects the output even on steps without motion) */
        const float base = t->hold_pitch ? t->pitch : pitch;
        const float new_pitch = fminf(high, fmaxf(low, base + pitch_delta));
        fput(pitch_at, new_pitch);
        fput(yaw_at, wrap_degrees(yaw + yaw_delta));
        fput(object + 0x108, wrap_degrees(new_pitch - orbit_pitch_offset(object)));
        fput(object + 0x120, wrap_degrees(fget(object + 0x120) + yaw_delta));
        t->pitch = new_pitch, t->input = orbit_step.mouse.object, t->hold_pitch = 1;
        static int said;
        if (!said && (yaw_delta || pitch_delta))
            said = 1, hos_log("mouse: TotK's free camera angles directly, %.2f degrees a count at sensitivity 1", DEG_PER_COUNT);
    }
    unlock();
    if (hos_totk_camera_trace() && (yaw_delta || pitch_delta))
        hos_log("camera trace: orbit yaw %.3f pitch %.3f before, turned %+.3f %+.3f", yaw_was, pitch_was, yaw_delta, pitch_delta);
    return 0;
}

/* ---- the cameras that add a stick turn to a base angle (the aiming camera): two loads per axis ---- */
enum { MODE_AIM, MODE_FINDER, MODE_ABILITY, MODE_COUNT };
static const char *const mode_names[MODE_COUNT] = {"aiming (bow, throw)", "Purah Pad camera", "ability"};
/* A stick load's flags. SKIP_OFFSET: the ability camera's offset mode (input +0x15c bit 8, Recall's cursor) moves a
   cursor by the stick, not the camera: the mouse stays in the stick there. LIMIT_160: past the ability camera's pitch
   limits (+0x1ac, +0x1b0) the stick moves the camera's distance instead; the mouse's share past the limit stays in the
   stick for that */
enum { SKIP_OFFSET = 1, LIMIT_160 = 2 };
static _Thread_local struct { uint64_t object, generation; float degrees; } pending[MODE_COUNT * 2];
static struct { uint64_t object, generation[2]; } taken[16];   /* (lock: a sample turns a camera axis once) */

static int take_once(uint64_t object, int axis, uint64_t generation) {
    int slot = 0;
    lock();
    for (int i = 0; i < 16; i++) {
        if (taken[i].object == object) { slot = i; goto found; }
        if (taken[i].generation[0] + taken[i].generation[1] < taken[slot].generation[0] + taken[slot].generation[1]) slot = i;
    }
    taken[slot].object = object, taken[slot].generation[0] = taken[slot].generation[1] = 0;
found:;
    const int fresh = taken[slot].generation[axis] != generation;
    taken[slot].generation[axis] = generation;
    unlock();
    return fresh;
}

/* The stick's load: the pad's part of the axis (the sample's), and the degrees left for the base's load */
static float load_stick(int mode, int axis, uint64_t camera, uint64_t input, float f, int flags) {
    const int pair = mode * 2 + axis;
    pending[pair].object = 0;
    if (!hos_totk_camera_native()) return f;
    const Sample m = sample_read();
    if (m.object != input || !m.accept || hos_now_ns() - m.when >= LIVE_NS) return f;
    if (!m.angle[0] && !m.angle[1]) return f;   /* (a step without the mouse keeps the game's value) */
    if ((flags & SKIP_OFFSET) && (*(const uint32_t *)GP(input + 0x15c) & 0x100)) return f;
    float degrees = m.angle[axis], out = m.pad[axis];
    if (!degrees || !take_once(camera, axis, m.generation)) degrees = 0;
    if ((flags & LIMIT_160) && degrees) {
        const float pitch = fget(camera + 0x160);
        float lo = fget(camera + 0x1ac), hi = fget(camera + 0x1b0);
        if (isfinite(pitch) && isfinite(lo) && isfinite(hi)) {
            if (lo > hi) { const float t = lo; lo = hi, hi = t; }
            const float want = pitch + degrees, kept = fminf(hi, fmaxf(lo, want));
            if (kept != want) {   /* (past the limit: that share of the mouse's stick moves the distance) */
                out += (f - m.pad[axis]) * ((want - kept) / degrees);
                degrees = kept - pitch;
            }
        }
    }
    pending[pair].object = camera, pending[pair].generation = m.generation, pending[pair].degrees = degrees;
    return out;
}

/* The base's load: the angle plus the degrees its stick's load left */
static float load_base(int mode, int axis, uint64_t camera, float f) {
    const int pair = mode * 2 + axis;
    if (pending[pair].object != camera) return f;
    pending[pair].object = 0;
    const float degrees = pending[pair].degrees;
    if (!degrees) return f;
    static int said[MODE_COUNT];
    if (!said[mode]) said[mode] = 1, hos_log("mouse: TotK's %s camera angles directly", mode_names[mode]);
    if (hos_totk_camera_trace())
        hos_log("camera trace: %s %s %.3f before, turned %+.3f", mode_names[mode], axis ? "pitch" : "yaw", f, degrees);
    return f + degrees;
}

/* (totk.aimStickY / totk.aimStickX, after f_8248eca0's ldr s1, [x22, #0x424] / [x22, #0x420]: the camera in x19, its
   input object in x22) */
int hos_site_totk_aim_stick_y(Ctx *c) { sreg_set(c, 1, load_stick(MODE_AIM, 1, c->x[19], c->x[22], sreg(c, 1), 0)); return 0; }
int hos_site_totk_aim_stick_x(Ctx *c) { sreg_set(c, 1, load_stick(MODE_AIM, 0, c->x[19], c->x[22], sreg(c, 1), 0)); return 0; }
/* (totk.aimPitch, after ldr s1, [x19, #0x15c], the pitch target the turn is added to; totk.aimYaw, after ldur s1,
   [x29, #-0x48], the yaw) */
int hos_site_totk_aim_pitch(Ctx *c) { sreg_set(c, 1, load_base(MODE_AIM, 1, c->x[19], sreg(c, 1))); return 0; }
int hos_site_totk_aim_yaw(Ctx *c) { sreg_set(c, 1, load_base(MODE_AIM, 0, c->x[19], sreg(c, 1))); return 0; }
/* (the Purah Pad camera, f_82492adc: totk.finderStickY / totk.finderStickX, after ldr s11, [x21, #0x424] / [x21, #0x420],
   the camera in x19 and its input object in x21; totk.finderPitch, after ldr s1, [x19, #0x50], the pitch the turn is
   taken from; totk.finderYaw, after ldr s1, [sp, #0x48], the yaw) */
int hos_site_totk_finder_stick_y(Ctx *c) { sreg_set(c, 11, load_stick(MODE_FINDER, 1, c->x[19], c->x[21], sreg(c, 11), 0)); return 0; }
int hos_site_totk_finder_stick_x(Ctx *c) { sreg_set(c, 11, load_stick(MODE_FINDER, 0, c->x[19], c->x[21], sreg(c, 11), 0)); return 0; }
int hos_site_totk_finder_pitch(Ctx *c) { sreg_set(c, 1, load_base(MODE_FINDER, 1, c->x[19], sreg(c, 1))); return 0; }
int hos_site_totk_finder_yaw(Ctx *c) { sreg_set(c, 1, load_base(MODE_FINDER, 0, c->x[19], sreg(c, 1))); return 0; }
/* (the ability camera, Ultrahand, Fuse, Ascend, Recall, Autobuild, f_824a3770: totk.abilityStickX / totk.abilityStickY,
   after ldr s8, [x23, #0x420] / ldr s14, [x23, #0x424], the camera in x19, its input object in x23; totk.abilityPitch,
   after ldr s0, [x19, #0x160], the pitch it clamps and takes along its eased curve; totk.abilityYaw, after ldur s1,
   [x29, #-0x50], the yaw) */
int hos_site_totk_ability_stick_x(Ctx *c) { sreg_set(c, 8, load_stick(MODE_ABILITY, 0, c->x[19], c->x[23], sreg(c, 8), SKIP_OFFSET)); return 0; }
int hos_site_totk_ability_stick_y(Ctx *c) {
    sreg_set(c, 14, load_stick(MODE_ABILITY, 1, c->x[19], c->x[23], sreg(c, 14), SKIP_OFFSET | LIMIT_160));
    return 0;
}
int hos_site_totk_ability_pitch(Ctx *c) { sreg_set(c, 0, load_base(MODE_ABILITY, 1, c->x[19], sreg(c, 0))); return 0; }
int hos_site_totk_ability_yaw(Ctx *c) { sreg_set(c, 1, load_base(MODE_ABILITY, 0, c->x[19], sreg(c, 1))); return 0; }

/* ---- HOS_TOTK_CAMERA_TRACE=1: each turn the mouse makes, in the log, for the test runs ---- */
int hos_totk_camera_trace(void) {
    static int on = -1;
    if (on < 0) on = env_on("HOS_TOTK_CAMERA_TRACE");
    return on;
}
