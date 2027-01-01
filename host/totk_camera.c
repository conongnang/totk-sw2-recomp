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

   - Ultrahand's held object reads the player's manipulation input, not the camera's processed stick: its controller
     (f_81dfb9b0; 1.4.3 main+0x1d58e80) gets the mouse's share after its per-axis power curves (totk.handInput, x at
     sp + 0x60, y in s15), TotK Recomp's hand_input. While that controller runs (hand_active) the mouse stays the camera
     input's even if the camera blocks input, and a horizontal shake of the mouse swings the right stick side to side
     (hos_totk_shake_step, TotK Recomp's mouse_shake_step), the game's way to detach a fused part.

   - (fix/cameras) The other cameras of TotK Recomp's list take the mouse the same way, a stick and a base load per axis
     (camera_load, its load sites): the scope, the horse, lock-on and the locked-on bow, shield surfing, the wakeboard,
     climbing (a wall, an object, a waterfall) and the two dialogue cameras. The free camera (TotK Recomp's freecam.c,
     MIT, as above) flies the view while the Debug tab's Free camera row is on (totk.freeCamera).

   0.08 degrees a count at sensitivity 1 on every path (TotK Recomp's rate, about 14 cm a turn at 800 DPI), times the
   menu's Mouse sensitivity (- and =). The game's own camera inversion turns the stick around, not the mouse; the menu's
   Invert mouse horizontal and vertical are the mouse's. The camera takes the mouse only while its input update ran in
   the last 150 ms and did not block input (+bit 0 of its flags: a menu, a cutscene); otherwise, and while L holds the
   ability wheel, the mouse is the right stick as in As the stick (hos_totk_mouse_native, nn_hid.c). */
#include "hos.h"
#include "game_host.h"
#include "../game/game.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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
/* Ultrahand's held object moves by its manipulation input (after that controller's power curves) times its speed at a
   full tilt: the mouse's part is HAND_PER_COUNT a count over the frame ratio at sensitivity 1, at most HAND_MAX full
   tilts a step. TotK Recomp's 0.01 moved the object too slowly here (the user's check of issue 7), so 0.03; the switch
   HOS_TOTK_HAND_SCALE (0.1-10, default 1) multiplies it on top of the Mouse sensitivity. The horizontal share is
   HAND_X_GAIN times that (the same check found sideways still slow at 0.03), HOS_TOTK_HAND_SCALE_X multiplying it */
#define HAND_PER_COUNT 0.03f
#define HAND_X_GAIN 2.0f
#define HAND_MAX 3.0f

extern volatile uint32_t hos_frame_vsyncs_bits;   /* (totk_frame.c: the frame in 60 Hz vsyncs, 0 the game's own step) */

/* ---- the sample of one camera input step ---- */
typedef struct {
    uint64_t object, generation;
    int64_t when;
    float pad[2];     /* (the pad's own processed stick, after the game's inversion: what the update stored without the mouse) */
    float angle[2];   /* (the mouse's turn in degrees: yaw, pitch, in the cameras' own sense) */
    float motion[2];  /* (the mouse's share of Ultrahand's held-object input, x and y: totk.handInput) */
    int accept;       /* (the update took input: its flags' bit 0 clear) */
    int swing;        /* (a mouse shake swings the right stick in this step or did in the last: pad[0] is 0 then) */
} Sample;

static volatile int lock_word;
static void lock(void) { while (__atomic_exchange_n(&lock_word, 1, __ATOMIC_ACQUIRE)) {} }
static void unlock(void) { __atomic_store_n(&lock_word, 0, __ATOMIC_RELEASE); }

static Sample sample;
static volatile int64_t last_input_ns;   /* (the camera input update last ran, accepting input) */
static volatile int last_accept;
static volatile int64_t hand_ns;         /* (Ultrahand's manipulation input last ran: totk.handInput) */

/* Ultrahand holds an object: its manipulation controller ran in the last 150 ms. The mouse is then the camera input's
   even while the camera blocks input, and its motion moves the held object */
static int hand_active(int64_t now) {
    const int64_t last = __atomic_load_n(&hand_ns, __ATOMIC_ACQUIRE);
    return last && now - last < LIVE_NS;
}

static int free_camera_driving(int64_t now);             /* (the free camera, below) */
static void free_camera_mouse(float right_deg, float down_deg);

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
    const int64_t now = hos_now_ns();
    if (wheel || (!last_accept && !hand_active(now) && !free_camera_driving(now)) || now - last_input_ns >= LIVE_NS) return -1;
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

/* A multiplier of the held object's mouse rate from the environment, read once (0.1-10; unset or invalid 1) */
static float env_scale(const char *name, float *cache) {
    if (*cache == 0) {
        const char *v = getenv(name);
        float f = v ? strtof(v, NULL) : 1.0f;
        *cache = f >= 0.1f && f <= 10.0f ? f : 1.0f;
        if (v) hos_log("mouse: Ultrahand's held object at %.2f times its mouse rate (%s)", *cache, name);
    }
    return *cache;
}
static float hand_scale(void) { static float c; return env_scale("HOS_TOTK_HAND_SCALE", &c); }
static float hand_scale_x(void) { static float c; return env_scale("HOS_TOTK_HAND_SCALE_X", &c); }

/* The mouse's counts as the share of Ultrahand's held-object input (x, y), HAND_PER_COUNT a count times the sensitivity
   over the frame ratio, at most HAND_MAX either way; the menu's Invert mouse rows and the game's inversion flags (bits
   1, 2) turn it around as TotK Recomp's camera_input does. Pure: tested by tests/test_totk_camera.py */
void hos_totk_mouse_hand(int32_t dx, int32_t dy, float sens, float ratio, uint32_t flags, int invert_x, int invert_y,
                         float motion[2]) {
    if (invert_x) dx = -dx;
    if (invert_y) dy = -dy;
    const float k = ratio > 0 && sens > 0 ? HAND_PER_COUNT * sens / ratio : 0;
    motion[0] = fminf(HAND_MAX, fmaxf(-HAND_MAX, (float)dx * k * HAND_X_GAIN * (flags & 2 ? -1.0f : 1.0f)));
    motion[1] = fminf(HAND_MAX, fmaxf(-HAND_MAX, -(float)dy * k * (flags & 4 ? -1.0f : 1.0f)));
}

/* ---- the mouse shake that detaches a fused part ----
   The game detaches a fused part when the right stick swings left and right a few times; on the Native path the mouse
   never reaches that stick. Once the mouse shakes while Ultrahand holds an object (horizontal swings of at least
   SHAKE_SWING_DEG of camera turn each, changing direction SHAKE_FOLLOW_TURNS times within SHAKE_WINDOW_NS of the first
   change), the right stick follows it: full tilt the way the mouse moves, each side held at least SHAKE_SIDE_NS (two
   frames at the game's 30 fps) so every side is read, neutral as soon as the mouse rests; SHAKE_IDLE_NS without motion
   ends the shake. Turning a held object back and forth at an ordinary pace takes longer than the window, and a
   reversal after a shorter swing starts the count again. TotK Recomp's mouse_shake_step; nn_hid.c puts the side on
   the right stick's x (hos_totk_mouse_shake) */
#define SHAKE_SWING_DEG 10.0f
#define SHAKE_FOLLOW_TURNS 2
#define SHAKE_WINDOW_NS 350000000LL
#define SHAKE_SIDE_NS 66666667LL
#define SHAKE_IDLE_NS 150000000LL
typedef struct { int dir, turns, side; float swing; int64_t first, side_from, moved; } MouseShake;

/* deg: this step's horizontal motion in degrees of camera turn. The right stick's side for this step: -1 / +1 while it
   follows the mouse's shake, 0 otherwise. Pure (but for the state): tested by tests/test_totk_camera.py */
int hos_totk_shake_step(MouseShake *s, float deg, int64_t now) {
    int following = s->turns >= SHAKE_FOLLOW_TURNS;
    if (!following && s->turns && now - s->first > SHAKE_WINDOW_NS) s->turns = 0;
    if (deg != 0) {
        const int d = deg > 0 ? 1 : -1;
        s->moved = now;
        if (d == s->dir) s->swing += fabsf(deg);
        else {
            if (following || (s->dir && s->swing >= SHAKE_SWING_DEG)) {
                if (!s->turns) s->first = now;
                s->turns++;
            } else s->turns = 0;
            s->dir = d, s->swing = fabsf(deg);
        }
        following = s->turns >= SHAKE_FOLLOW_TURNS;
    } else if (following && now - s->moved >= SHAKE_IDLE_NS) {   /* (the shake is over) */
        *s = (MouseShake){0};
        return 0;
    }
    if (!following) return 0;
    if (s->side && now - s->side_from < SHAKE_SIDE_NS) return s->side;   /* (a side is read before the next) */
    const int want = deg != 0 ? s->dir : 0;                               /* (neutral while the mouse rests) */
    if (want != s->side) s->side = want, s->side_from = now;
    return s->side;
}

static volatile int shake_side;
/* nn_hid.c, with each read while the camera takes the mouse: the right stick's x side a mouse shake holds, -1 / +1, or
   0 */
int hos_totk_mouse_shake(void) { return __atomic_load_n(&shake_side, __ATOMIC_RELAXED); }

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
        const int hand = hand_active(now);
        int32_t dx = 0, dy = 0;
        if (free_camera_driving(now)) {   /* (the free camera flies the view: the mouse turns it, not the game's camera) */
            hos_mouse_cam_take(&dx, &dy);
            const float k = DEG_PER_COUNT * (float)hos_mouse_sensitivity();
            if (dx || dy)
                free_camera_mouse((float)dx * k * (HOS_SETTING(invert_mouse_horizontal, 0) ? -1.0f : 1.0f),
                                  (float)dy * k * (HOS_SETTING(invert_mouse_vertical, 0) ? -1.0f : 1.0f));
            __atomic_store_n(&shake_side, 0, __ATOMIC_RELAXED);
            lock();
            next.generation = sample.generation + 1;
            sample = next;
            unlock();
            return 0;
        }
        /* (while Ultrahand holds an object the mouse is taken even if the camera blocks input: it moves the object) */
        if (accept || hand) hos_mouse_cam_take(&dx, &dy);
        const float sens = (float)hos_mouse_sensitivity(), ratio = frame_ratio();
        const int invert_x = HOS_SETTING(invert_mouse_horizontal, 0), invert_y = HOS_SETTING(invert_mouse_vertical, 0);
        /* Ultrahand holding an object: a shake of the mouse swings the right stick with it. That swing is the mouse's
           own motion, which turns the camera in degrees already: the camera's stick loads take the right stick's x as
           0 while it swings (this step's stick may still carry the last step's side) */
        static MouseShake shake;
        static int last_side;
        int side = 0;
        if (hand) side = hos_totk_shake_step(&shake, (float)(invert_x ? -dx : dx) * DEG_PER_COUNT * sens, now);
        else shake = (MouseShake){0};
        __atomic_store_n(&shake_side, side, __ATOMIC_RELAXED);
        if (side) {
            static int said;
            if (!said) said = 1, hos_log("mouse: a shake while Ultrahand holds an object swings the right stick with it");
        }
        if (side || last_side) next.pad[0] = 0, next.swing = 1;
        last_side = side;
        if (dx || dy) {
            float stick[2];
            hos_totk_mouse_turn(dx, dy, sens, ratio, flags, invert_x, invert_y, next.angle, stick);
            hos_totk_mouse_hand(dx, dy, sens * hand_scale(), ratio, flags, invert_x, invert_y, next.motion);
            next.motion[0] = fminf(HAND_MAX, fmaxf(-HAND_MAX, next.motion[0] * hand_scale_x()));
            if (accept) {
                sreg_set(c, 9, x + stick[0]);
                sreg_set(c, 10, y + stick[1]);
                moved_object = object;
            }
            if (hos_totk_camera_trace()) hos_log("camera trace: input took dx %d dy %d counts (sensitivity %.2f, ratio %.3f%s%s)", dx, dy,
                                                 sens, ratio, accept ? "" : ", camera blocked", hand ? ", Ultrahand holds" : "");
            static int said;
            if (!said && accept) said = 1, hos_log("mouse: TotK's camera input takes the mouse after the stick's dead zone, clamp and exponent");
        }
    } else __atomic_store_n(&shake_side, 0, __ATOMIC_RELAXED);   /* (a side left set would hold the stick at full tilt) */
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

/* (nn_hid.c, each read of the controller while Native is on: ZR or R held, the bow's aim or the game's own use of the
   stick) */
static volatile int aim_buttons;
void hos_totk_aim_buttons(int held) { __atomic_store_n(&aim_buttons, held, __ATOMIC_RELAXED); }

/* (totk.orbitState, before f_803551d8's ldr w8, [x20, #0x188], w10 the distance state the orbit chose, which it stores
   at +0x180 next; every way to that store passes here) The orbit's manual state 4 integrates its pitch and its distance
   from the stick. The mouse's degrees bypass those integrators, so entering 4 while the camera eases back from aiming
   (or another close-up) latched the close-up's distance: the camera stayed close behind Link after aiming with the
   mouse. While the mouse holds this orbit's pitch, the pad's stick is at rest, ZR and R are up, no lock-on (input
   +0x148 bit 5) or override (+0x15c bit 6) drives it and +0x188 asks for nothing, the automatic-distance state 3 is
   chosen instead, which keeps the game's own distance curve, its easing and its collision. TotK Recomp's orbit_state
   (Switch 1 1.4.3 main+0x18ea34, the same code; MIT, as above). HOS_TOTK_ORBIT_STATE=0: the game's state always */
int hos_site_totk_orbit_state(Ctx *c) {
    static int on = -1;
    if (on < 0) on = env_on_or("HOS_TOTK_ORBIT_STATE", 1);
    const uint64_t object = c->x[20];
    if (!on || !object || (uint32_t)c->x[10] != 4 || !hos_totk_camera_native()) return 0;
    uint32_t request;
    memcpy(&request, GP(object + 0x188), 4);
    if (request) return 0;
    const Sample m = sample_read();
    uint64_t input;
    memcpy(&input, GP(object + 0x20), 8);
    if (!input || m.object != input || !m.accept || hos_now_ns() - m.when >= LIVE_NS || m.pad[0] != 0 || m.pad[1] != 0 ||
        __atomic_load_n(&aim_buttons, __ATOMIC_RELAXED))
        return 0;
    uint64_t held;
    memcpy(&held, GP(input + 0x148), 8);
    const uint8_t override = *(const uint8_t *)GP(input + 0x15c);
    if ((held & 0x20) || (override & 0x40)) return 0;
    lock();
    const Orbit *t = orbit_track(object);
    const int owned = t->input == input && t->hold_pitch;
    unlock();
    if (!owned) return 0;
    c->x[10] = 3;   /* (a w register's write: the upper half 0) */
    static int said;
    if (!said) said = 1, hos_log("mouse: TotK's free camera keeps its automatic distance (state 3) while the mouse holds it");
    if (hos_totk_camera_trace()) hos_log("camera trace: orbit state 4 -> 3 (the mouse holds the pitch)");
    return 0;
}

/* ---- the cameras that add a stick turn to a base angle: two loads per axis ----
   Each of TotK's player camera modes turns by the processed stick (input +0x420 x, +0x424 y) times its own speeds and
   the frame time and adds that to a base angle. Per axis one site runs after the stick's load, which then gets the
   pad's part only (the mouse's share taken back out), and one after the base angle's load, which gets the mouse's
   degrees, once a sample; the game's clamps, collision and blends run on the result. TotK Recomp's camera_load and its
   load_sites (runtime/mouse_direct.c; MIT, as above), each site found again in the Switch 2 main
   (docs/totk/branch-camera.md, docs/totk/branch-cameras.md). Every mode turns by -K x and -K y for a stick (x, y), as
   the free orbit does: the sample's angle[] is added as it is. */
enum {
    MODE_AIM, MODE_FINDER, MODE_ABILITY, MODE_SCOPE, MODE_HORSE, MODE_LOCKON, MODE_LOCKON_AIM, MODE_SHIELD,
    MODE_WAKEBOARD, MODE_TAIL, MODE_CLIMB, MODE_WATERFALL, MODE_TALK, MODE_TALK_MANUAL, MODE_COUNT
};
static const char *const mode_names[MODE_COUNT] = {
    "aiming (bow, throw)", "Purah Pad camera", "ability", "scope", "horse", "lock-on", "bow lock-on", "shield surfing",
    "wakeboard", "climbing", "climbing an object", "waterfall climbing", "dialogue (multi-talk)", "dialogue (talk)"};
/* A stick load's flags. SKIP_OFFSET: the ability camera's offset mode (input +0x15c bit 8, Recall's cursor) moves a
   cursor by the stick, not the camera: the mouse stays in the stick there. LIMIT_160: past the camera's pitch limits
   (+0x1ac, +0x1b0; the ability camera and the scope) the stick moves the camera's distance instead; the mouse's share
   past the limit stays in the stick for that. EPSILON: the load is also the mode's test for input, so with the pad's axis
   at rest and the mouse moving it gives +-1e-12 in the mouse's direction (input, no turn) instead of 0. KEEP_STICK: the
   value stays the game's, mouse and all (another parameter follows it); the turn made from it is cut to the pad's share
   at its ROLE_SHARE load */
enum { SKIP_OFFSET = 1, LIMIT_160 = 2, EPSILON = 4, KEEP_STICK = 8 };
/* ROLE_BASE_KEEP: a base load another base load of the same turn follows (lock-on reads its turn twice) */
enum { ROLE_STICK, ROLE_BASE, ROLE_BASE_KEEP, ROLE_SHARE };
typedef struct {
    uint8_t mode, axis, role, input, reg, wide, flags;   /* (input: the input object's x register; reg: the loaded
                                                             register, s<reg>, or w<reg> holding a float's bits if wide) */
} LoadSite;
static _Thread_local struct { uint64_t object, generation; float degrees; } pending[MODE_COUNT * 2];
static _Thread_local struct { uint64_t object; float pad, total; } share[MODE_COUNT * 2];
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
static float load_stick(const LoadSite *s, uint64_t camera, uint64_t input, float f) {
    const int pair = s->mode * 2 + s->axis;
    pending[pair].object = 0;
    if (!hos_totk_camera_native()) return f;
    const Sample m = sample_read();
    if (m.object != input || !m.accept || hos_now_ns() - m.when >= LIVE_NS) return f;
    if (!m.angle[0] && !m.angle[1] && !m.swing) return f;   /* (a step without the mouse keeps the game's value) */
    if ((s->flags & SKIP_OFFSET) && (*(const uint32_t *)GP(input + 0x15c) & 0x100)) return f;
    const float mouse = f - m.pad[s->axis];
    float degrees = m.angle[s->axis], out = m.pad[s->axis];
    if (s->flags & KEEP_STICK) {
        out = f;
        share[pair].object = camera, share[pair].pad = m.pad[s->axis], share[pair].total = f;
    } else if ((s->flags & EPSILON) && out == 0 && mouse != 0)
        out = copysignf(1e-12f, mouse);
    if (!degrees || !take_once(camera, s->axis, m.generation)) degrees = 0;
    if ((s->flags & LIMIT_160) && degrees) {
        const float pitch = fget(camera + 0x160);
        float lo = fget(camera + 0x1ac), hi = fget(camera + 0x1b0);
        if (isfinite(pitch) && isfinite(lo) && isfinite(hi)) {
            if (lo > hi) { const float t = lo; lo = hi, hi = t; }
            const float want = pitch + degrees, kept = fminf(hi, fmaxf(lo, want));
            if (kept != want) {   /* (past the limit: that share of the mouse's stick moves the distance) */
                out += mouse * ((want - kept) / degrees);
                degrees = kept - pitch;
            }
        }
    }
    pending[pair].object = camera, pending[pair].generation = m.generation, pending[pair].degrees = degrees;
    return out;
}

/* The base's load: the angle plus the degrees its stick's load left (ROLE_BASE_KEEP leaves them for the next one) */
static float load_base(const LoadSite *s, uint64_t camera, float f) {
    const int pair = s->mode * 2 + s->axis;
    if (pending[pair].object != camera) return f;
    if (s->role != ROLE_BASE_KEEP) pending[pair].object = 0;
    const float degrees = pending[pair].degrees;
    if (!degrees) return f;   /* (f + 0 would turn a -0 the game loads into +0) */
    static int said[MODE_COUNT];
    if (!said[s->mode]) said[s->mode] = 1, hos_log("mouse: TotK's %s camera angles directly", mode_names[s->mode]);
    if (hos_totk_camera_trace())
        hos_log("camera trace: %s %s %.3f before, turned %+.3f", mode_names[s->mode], s->axis ? "pitch" : "yaw", f, degrees);
    return f + degrees;
}

/* A turn the game made from a KEEP_STICK load's total t as K * -t|t| (shield surfing, the wakeboard: their pitch squares
   the stick), cut to the pad's part p: K * -p|p|, the mouse's part being degrees at the base's load */
static float load_share_cut(const LoadSite *s, uint64_t camera, float f) {
    const int pair = s->mode * 2 + s->axis;
    if (share[pair].object != camera) return f;
    share[pair].object = 0;
    const float p = share[pair].pad, t = share[pair].total;
    return t != 0 && isfinite(f) ? f * (p * fabsf(p)) / (t * fabsf(t)) : f;
}

/* A site after one of those loads: the camera in x19, the loaded value in s<reg> (or w<reg>), rewritten */
static int camera_load(Ctx *c, const LoadSite *s) {
    float f;
    if (s->wide) { const uint32_t b = (uint32_t)c->x[s->reg]; memcpy(&f, &b, 4); }
    else f = sreg(c, s->reg);
    const uint64_t camera = c->x[19];
    const float g = s->role == ROLE_STICK ? load_stick(s, camera, c->x[s->input], f)
                  : s->role == ROLE_SHARE ? load_share_cut(s, camera, f) : load_base(s, camera, f);
    if (memcmp(&g, &f, 4)) {
        if (s->wide) { uint32_t b; memcpy(&b, &g, 4); c->x[s->reg] = b; }   /* (a w register's write: the upper half 0) */
        else sreg_set(c, s->reg, g);
    }
    return 0;
}

#define LOAD_SITE(fn, mode, axis, role, input, reg, wide, flags) \
    int hos_site_totk_##fn(Ctx *c) { static const LoadSite s = {mode, axis, role, input, reg, wide, flags}; return camera_load(c, &s); }
/* The aiming camera (the bow, throwing; f_8248eca0): totk.aimStickY / totk.aimStickX after ldr s1, [x22, #0x424] /
   [x22, #0x420]; totk.aimPitch after ldr s1, [x19, #0x15c], the pitch target the turn is added to; totk.aimYaw after
   ldur s1, [x29, #-0x48], the yaw */
LOAD_SITE(aim_stick_y, MODE_AIM, 1, ROLE_STICK, 22, 1, 0, 0)
LOAD_SITE(aim_stick_x, MODE_AIM, 0, ROLE_STICK, 22, 1, 0, 0)
LOAD_SITE(aim_pitch, MODE_AIM, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(aim_yaw, MODE_AIM, 0, ROLE_BASE, 0, 1, 0, 0)
/* The Purah Pad camera (f_82492adc): the stick in s11 (input in x21), the pitch [x19 + 0x50] and yaw [sp + 0x48] in s1 */
LOAD_SITE(finder_stick_y, MODE_FINDER, 1, ROLE_STICK, 21, 11, 0, 0)
LOAD_SITE(finder_stick_x, MODE_FINDER, 0, ROLE_STICK, 21, 11, 0, 0)
LOAD_SITE(finder_pitch, MODE_FINDER, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(finder_yaw, MODE_FINDER, 0, ROLE_BASE, 0, 1, 0, 0)
/* The ability camera (Ultrahand, Fuse, Ascend, Recall, Autobuild; f_824a3770): the stick in s8 and s14 (input in x23),
   the pitch +0x160 in s0 (before its clamp and eased curve), the yaw [x29 - 0x50] in s1 */
LOAD_SITE(ability_stick_x, MODE_ABILITY, 0, ROLE_STICK, 23, 8, 0, SKIP_OFFSET)
LOAD_SITE(ability_stick_y, MODE_ABILITY, 1, ROLE_STICK, 23, 14, 0, SKIP_OFFSET | LIMIT_160)
LOAD_SITE(ability_pitch, MODE_ABILITY, 1, ROLE_BASE, 0, 0, 0, 0)
LOAD_SITE(ability_yaw, MODE_ABILITY, 0, ROLE_BASE, 0, 1, 0, 0)
/* (fix/cameras) The scope (f_82490c48): the stick in s0 and s10 (input in x23), the pitch +0x160 in s0 as the ability
   camera's, the yaw [sp + 0x58] in s1 */
LOAD_SITE(scope_stick_x, MODE_SCOPE, 0, ROLE_STICK, 23, 0, 0, 0)
LOAD_SITE(scope_stick_y, MODE_SCOPE, 1, ROLE_STICK, 23, 10, 0, LIMIT_160)
LOAD_SITE(scope_pitch, MODE_SCOPE, 1, ROLE_BASE, 0, 0, 0, 0)
LOAD_SITE(scope_yaw, MODE_SCOPE, 0, ROLE_BASE, 0, 1, 0, 0)
/* The horse camera (f_8249b9cc yaw, f_8249bb94 pitch): the stick in s8 (input in x20, x21), the yaw +0x68 and pitch
   +0x64 in s1 */
LOAD_SITE(horse_stick_x, MODE_HORSE, 0, ROLE_STICK, 20, 8, 0, 0)
LOAD_SITE(horse_yaw, MODE_HORSE, 0, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(horse_stick_y, MODE_HORSE, 1, ROLE_STICK, 21, 8, 0, 0)
LOAD_SITE(horse_pitch, MODE_HORSE, 1, ROLE_BASE, 0, 1, 0, 0)
/* Lock-on (f_824a7c6c): the stick in s1 (input in x24); the step's turn [sp + 0x20] is loaded twice per axis (s0, then
   s9 / s10), and it is that turn that moves the offset from the target and gets the degrees */
LOAD_SITE(lock_on_stick_x, MODE_LOCKON, 0, ROLE_STICK, 24, 1, 0, 0)
LOAD_SITE(lock_on_yaw_turn, MODE_LOCKON, 0, ROLE_BASE_KEEP, 0, 0, 0, 0)
LOAD_SITE(lock_on_yaw, MODE_LOCKON, 0, ROLE_BASE, 0, 9, 0, 0)
LOAD_SITE(lock_on_stick_y, MODE_LOCKON, 1, ROLE_STICK, 24, 1, 0, 0)
LOAD_SITE(lock_on_pitch_turn, MODE_LOCKON, 1, ROLE_BASE_KEEP, 0, 0, 0, 0)
LOAD_SITE(lock_on_pitch, MODE_LOCKON, 1, ROLE_BASE, 0, 10, 0, 0)
/* The bow drawn while locked on (f_8249f594): the stick in s9 (input in x21), the pitch +0x198 and yaw +0x19c offsets in s1 */
LOAD_SITE(bow_lock_on_stick_y, MODE_LOCKON_AIM, 1, ROLE_STICK, 21, 9, 0, 0)
LOAD_SITE(bow_lock_on_pitch, MODE_LOCKON_AIM, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(bow_lock_on_stick_x, MODE_LOCKON_AIM, 0, ROLE_STICK, 21, 9, 0, 0)
LOAD_SITE(bow_lock_on_yaw, MODE_LOCKON_AIM, 0, ROLE_BASE, 0, 1, 0, 0)
/* Shield surfing (f_824a0a24) and the wakeboard (f_824ab23c), one template: stick x in s1 (also the input test), stick
   y in s0 kept, the pitch (+0xdc, +0xd8) in s0, its turn [sp + 0x14] in s0 cut to the pad's share, the yaw [sp + 0x3c]
   in s10 (input in x22) */
LOAD_SITE(shield_stick_x, MODE_SHIELD, 0, ROLE_STICK, 22, 1, 0, EPSILON)
LOAD_SITE(shield_stick_y, MODE_SHIELD, 1, ROLE_STICK, 22, 0, 0, KEEP_STICK)
LOAD_SITE(shield_pitch, MODE_SHIELD, 1, ROLE_BASE, 0, 0, 0, 0)
LOAD_SITE(shield_pitch_turn, MODE_SHIELD, 1, ROLE_SHARE, 0, 0, 0, 0)
LOAD_SITE(shield_yaw, MODE_SHIELD, 0, ROLE_BASE, 0, 10, 0, 0)
LOAD_SITE(wakeboard_stick_x, MODE_WAKEBOARD, 0, ROLE_STICK, 22, 1, 0, EPSILON)
LOAD_SITE(wakeboard_stick_y, MODE_WAKEBOARD, 1, ROLE_STICK, 22, 0, 0, KEEP_STICK)
LOAD_SITE(wakeboard_pitch, MODE_WAKEBOARD, 1, ROLE_BASE, 0, 0, 0, 0)
LOAD_SITE(wakeboard_pitch_turn, MODE_WAKEBOARD, 1, ROLE_SHARE, 0, 0, 0, 0)
LOAD_SITE(wakeboard_yaw, MODE_WAKEBOARD, 0, ROLE_BASE, 0, 10, 0, 0)
/* Climbing (f_824a53d8): the stick in s12 and s13 (input in x20), the yaw +0xc0 in s0, the pitch +0xb4 in s1 */
LOAD_SITE(tail_stick_x, MODE_TAIL, 0, ROLE_STICK, 20, 12, 0, 0)
LOAD_SITE(tail_stick_y, MODE_TAIL, 1, ROLE_STICK, 20, 13, 0, 0)
LOAD_SITE(tail_yaw, MODE_TAIL, 0, ROLE_BASE, 0, 0, 0, 0)
LOAD_SITE(tail_pitch, MODE_TAIL, 1, ROLE_BASE, 0, 1, 0, 0)
/* Climbing an object (f_82493f18): the stick in s1 (input in x24), the pitch +0x88 (after its pre-indexed load: s1
   alone changes, x22 stays the game's) and yaw +0x90 in s1 */
LOAD_SITE(climb_stick_y, MODE_CLIMB, 1, ROLE_STICK, 24, 1, 0, 0)
LOAD_SITE(climb_pitch, MODE_CLIMB, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(climb_stick_x, MODE_CLIMB, 0, ROLE_STICK, 24, 1, 0, 0)
LOAD_SITE(climb_yaw, MODE_CLIMB, 0, ROLE_BASE, 0, 1, 0, 0)
/* Climbing a waterfall (f_824adaa4): stick x in s12 (input in x22), the yaw it made, [sp + 0x2c], loaded as bits into w8
   (its vertical axis moves the camera's height and keeps the mouse) */
LOAD_SITE(waterfall_stick_x, MODE_WATERFALL, 0, ROLE_STICK, 22, 12, 0, 0)
LOAD_SITE(waterfall_yaw, MODE_WATERFALL, 0, ROLE_BASE, 0, 8, 1, 0)
/* The dialogue cameras: multi-talk (f_8249589c; the stick in s11, input in x23, the x load also its input test; pitch
   +0x5c, yaw +0x64 in s1) and talk (f_82499730; the stick in s9, input in x24; pitch +0x74, yaw +0x7c in s1) */
LOAD_SITE(talk_stick_y, MODE_TALK, 1, ROLE_STICK, 23, 11, 0, 0)
LOAD_SITE(talk_pitch, MODE_TALK, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(talk_stick_x, MODE_TALK, 0, ROLE_STICK, 23, 11, 0, EPSILON)
LOAD_SITE(talk_yaw, MODE_TALK, 0, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(talk_manual_stick_y, MODE_TALK_MANUAL, 1, ROLE_STICK, 24, 9, 0, 0)
LOAD_SITE(talk_manual_pitch, MODE_TALK_MANUAL, 1, ROLE_BASE, 0, 1, 0, 0)
LOAD_SITE(talk_manual_stick_x, MODE_TALK_MANUAL, 0, ROLE_STICK, 24, 9, 0, 0)
LOAD_SITE(talk_manual_yaw, MODE_TALK_MANUAL, 0, ROLE_BASE, 0, 1, 0, 0)

/* ---- Ultrahand's held object ---- */
/* (totk.handInput, before f_81dfb9b0's str w8, [sp, #0x48], after the manipulation controller's per-axis power curves;
   1.4.3 main+0x1d59460) Ultrahand reads the player's manipulation input, not the camera's processed stick: x at
   [sp + 0x60], y in s15, the controller in x19. The mouse's share of the latest sample is added once a sample, the
   keyboard's and the pads' input kept */
int hos_site_totk_hand_input(Ctx *c) {
    const int64_t now = hos_now_ns();
    __atomic_store_n(&hand_ns, now, __ATOMIC_RELEASE);
    if (!hos_totk_camera_native()) return 0;
    static _Thread_local uint64_t object, generation;
    const Sample m = sample_read();
    if (m.generation == generation && object == c->x[19]) return 0;
    object = c->x[19], generation = m.generation;
    if (!m.motion[0] && !m.motion[1]) return 0;
    if (now - m.when >= LIVE_NS) return 0;
    const uint64_t x_at = c->x[31] + 0x60;
    const float x = fget(x_at), y = sreg(c, 15);
    fput(x_at, x + m.motion[0]);
    sreg_set(c, 15, y + m.motion[1]);
    static int said;
    if (!said) said = 1, hos_log("mouse: Ultrahand's held object takes the mouse after its manipulation input's power curves");
    if (hos_totk_camera_trace())
        hos_log("camera trace: held object input x %.3f y %.3f before, added %+.3f %+.3f", x, y, m.motion[0], m.motion[1]);
    return 0;
}

/* ---- the free camera (TotK Recomp's freecam set, runtime/freecam.c; MIT, as above) ----
   The view leaves Link and flies while the game goes on, with the Debug tab's Free camera row on (behind Debug tools,
   off by default, as the row is for every game: nn_hid.c then hands the sticks and R / L to the free camera instead of
   the game, hos_free_camera_input). The camera component update (f_80700120; 1.4.3 main+0x628460) copies the
   component's eye (+0xe8), target (+0x110) and up (+0x128) into its sead camera; a non-zero eye at +0x180 or target at
   +0x198 replaces that pose for one update (the game clears them), and an up offset at +0x200 (three floats) is added
   to the up vector. totk.freeCamera runs before the load every way to that copy passes (f_80700120+0x274, 1.4.3
   main+0x6286d4) and writes the overrides; the game's own eye and target stay as they are, so the game camera takes over
   at once when the row goes off, and the up offset is put back then.
   Which components: a frame updates several; those sharing the player camera's pose must all move. The first one seen
   away from the default pose (eye (0, 0, 10) toward the origin) anchors the pick, and every one whose eye is within
   FREE_MATCH_M of the anchor is driven; with none updated for FREE_LOST_NS (a load replaced them) the next anchors again.
   The game's own eye jumping more than FREE_JUMP_M in a step (a load reusing the component: the title's camera became
   the world's, a warp) starts the flight again where the game camera now is: the row turned on before the world loads
   would otherwise fly the title scene's pose.
   The left stick flies along the view and to the side, R and L (or Page Up and Page Down) up and down, Ctrl faster, the
   right stick and the mouse turn; the speed is in metres a wall-clock second, the same at any frame rate */
#define FREE_SPEED 8.0
#define FREE_FAST 30.0
#define FREE_TURN_DEG_S 110.0
#define FREE_PITCH_MAX 85.0
#define FREE_TARGET_M 10.0
#define FREE_MATCH_M 2.0
#define FREE_LOST_NS 500000000LL
#define FREE_JUMP_M 50.0
#define FREE_STEP_MAX_S 0.1
#define FREE_DRIVEN 8
int game_setting_get(const char *key);       /* (the settings by key, game/game.h) */
uint64_t hos_free_camera_input(int *height);  /* nn_hid.c */
int hos_key_down(int vk);                     /* (a key held, Windows' virtual-key code) */

typedef struct {
    int started, anchored, n;
    double pos[3], yaw, pitch, anchor[3], mouse[2], game_eye[3];   /* (radians; yaw 0 looks along +z, pitch > 0 up; mouse: degrees not yet applied) */
    int64_t last_step, anchor_seen;
    struct { uint64_t cam; int64_t seen; float up_offset[3]; } driven[FREE_DRIVEN];
} FreeCam;
static FreeCam fc;
static volatile int64_t free_driven_ns;   /* (the free camera last drove a component: the mouse is its own then) */

/* The Debug tab's Free camera row is on (Debug tools on too) */
static int free_camera_row(void) { return game_setting_get("debug_tools") && game_setting_get("free_camera"); }

/* The free camera drives the view: the camera input site gives it the mouse's turn instead of the game's camera */
static int free_camera_driving(int64_t now) {
    const int64_t last = __atomic_load_n(&free_driven_ns, __ATOMIC_ACQUIRE);
    return last && now - last < LIVE_NS;
}
static void free_camera_mouse(float right_deg, float down_deg) {
    lock();
    fc.mouse[0] += right_deg, fc.mouse[1] += down_deg;
    unlock();
}

static void read3(uint64_t at, double v[3]) { memcpy(v, GP(at), 3 * sizeof(double)); }
static int free_at_default(const double eye[3], const double target[3]) {
    return eye[0] == 0 && eye[1] == 0 && eye[2] == 10 && target[0] == 0 && target[1] == 0 && target[2] == 0;
}
static void free_direction(const FreeCam *f, double d[3]) {
    d[0] = sin(f->yaw) * cos(f->pitch), d[1] = sin(f->pitch), d[2] = cos(f->yaw) * cos(f->pitch);
}

/* One flight step of `dt` seconds: the free camera's input (axes as 16-bit fields lx, ly, rx, ry; height -1..1), the
   mouse's degrees (right, down) and Ctrl. Pure: tested by tests/test_totk_camera.py */
void hos_totk_free_step(FreeCam *f, double dt, uint64_t axes, int height, const double mouse[2], int fast) {
    if (dt <= 0) return;
    if (dt > FREE_STEP_MAX_S) dt = FREE_STEP_MAX_S;
    double a[4];
    for (int i = 0; i < 4; i++) a[i] = fmax(-1.0, fmin(1.0, (int16_t)(axes >> (16 * i)) / 32767.0));
    const double turn = FREE_TURN_DEG_S * M_PI / 180 * dt, limit = FREE_PITCH_MAX * M_PI / 180;
    f->yaw = remainder(f->yaw - a[2] * turn - mouse[0] * M_PI / 180, 2 * M_PI);
    f->pitch = fmax(-limit, fmin(limit, f->pitch + a[3] * turn - mouse[1] * M_PI / 180));
    double d[3];
    free_direction(f, d);
    const double rl = sqrt(d[0] * d[0] + d[2] * d[2]);
    const double right[3] = {-d[2] / rl, 0, d[0] / rl};   /* (level: d x +y) */
    const double dist = (fast ? FREE_FAST : FREE_SPEED) * dt;
    for (int k = 0; k < 3; k++) f->pos[k] += (d[k] * a[1] + right[k] * a[0]) * dist;
    f->pos[1] += height * dist;
}

/* (HOS_TOTK_MOTION_TRACE=<csv>, diagnostic) Every update of a camera component: the time, the component, its eye and target (the
   target follows Link), the frame's step as the host gives it now and the global 30 Hz ratio the engine holds (build
   6fc84352's 0x83b8c438): whether Link, the camera and the step move evenly (docs/totk/branch-deck41.md) */
static void motion_trace(uint64_t cam) {
    static FILE *f;
    static int state;   /* (0 not asked, 1 on, 2 off) */
    if (state == 2) return;
    lock();
    if (!state) {
        const char *path = getenv("HOS_TOTK_MOTION_TRACE");
        f = path && *path && hos_game_is_totk() ? fopen(path, "w") : NULL;
        state = f ? 1 : 2;
        if (f) fputs("ns,cam,ex,ey,ez,tx,ty,tz,vsyncs,ratio\n", f);
    }
    if (f) {
        double eye[3], target[3];
        float vsyncs, ratio;
        const uint32_t bits = __atomic_load_n(&hos_frame_vsyncs_bits, __ATOMIC_RELAXED);
        read3(cam + 0xe8, eye), read3(cam + 0x110, target);
        memcpy(&vsyncs, &bits, 4), memcpy(&ratio, GP(0x83b8c438), 4);
        fprintf(f, "%lld,%llx,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f\n", (long long)hos_now_ns(), (unsigned long long)cam, eye[0], eye[1],
                eye[2], target[0], target[1], target[2], vsyncs, ratio);
    }
    unlock();
}

/* (totk.freeCamera, before f_80700120's ldr x8, [x19, #0x18]: the camera component in x19) */
int hos_site_totk_free_camera(Ctx *c) {
    const uint64_t cam = c->x[19];
    const int on = free_camera_row();
    if (cam) motion_trace(cam);
    if ((!on && !fc.n) || !cam) return 0;   /* (the common case) */
    const int64_t now = hos_now_ns();
    lock();
    int i = -1;
    for (int k = 0; k < fc.n; k++)
        if (fc.driven[k].cam == cam) i = k;
    if (!on) {   /* (put the up offset back, and forget components a load freed) */
        if (i >= 0) hos_guest_copy(cam + 0x200, fc.driven[i].up_offset, 12), fc.driven[i] = fc.driven[--fc.n];
        for (int k = fc.n - 1; k >= 0; k--)
            if (now - fc.driven[k].seen > FREE_LOST_NS) fc.driven[k] = fc.driven[--fc.n];
        if (!fc.n) fc.started = fc.anchored = 0;
        unlock();
        return 0;
    }
    if (fc.anchored && now - fc.anchor_seen > FREE_LOST_NS) fc.anchored = 0;   /* (a load replaced the components) */
    double eye[3], target[3];
    read3(cam + 0xe8, eye), read3(cam + 0x110, target);
    if (i < 0) {   /* (a new component joins while it shares the anchor's eye) */
        const double dx = eye[0] - fc.anchor[0], dy = eye[1] - fc.anchor[1], dz = eye[2] - fc.anchor[2];
        if (free_at_default(eye, target) || (fc.anchored && dx * dx + dy * dy + dz * dz > FREE_MATCH_M * FREE_MATCH_M)) {
            unlock();
            return 0;
        }
        if (!fc.anchored) memcpy(fc.anchor, eye, sizeof fc.anchor), fc.anchored = 1;
        if (fc.n == FREE_DRIVEN) {   /* (full after several loads: the one unseen longest was freed) */
            int oldest = 0;
            for (int k = 1; k < fc.n; k++)
                if (fc.driven[k].seen < fc.driven[oldest].seen) oldest = k;
            fc.driven[oldest] = fc.driven[--fc.n];
        }
        i = fc.n++;
        fc.driven[i].cam = cam;
        memcpy(fc.driven[i].up_offset, GP(cam + 0x200), 12);
        hos_log("free camera: driving camera component %#llx", (unsigned long long)cam);
    }
    if (fc.started) {   /* (the game's camera jumped: a load or a warp starts the flight again there) */
        const double dx = eye[0] - fc.game_eye[0], dy = eye[1] - fc.game_eye[1], dz = eye[2] - fc.game_eye[2];
        if (dx * dx + dy * dy + dz * dz > FREE_JUMP_M * FREE_JUMP_M) {
            fc.started = 0;
            memcpy(fc.anchor, eye, sizeof fc.anchor), fc.anchored = 1;
        }
    }
    memcpy(fc.game_eye, eye, sizeof fc.game_eye);
    if (!fc.started) {   /* (it starts where the game camera is, looking at its target) */
        const double d[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
        const double len = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        memcpy(fc.pos, eye, sizeof fc.pos);
        fc.yaw = len > 1e-6 ? atan2(d[0], d[2]) : 0;
        fc.pitch = len > 1e-6 ? asin(fmax(-1.0, fmin(1.0, d[1] / len))) : 0;
        fc.mouse[0] = fc.mouse[1] = 0;
        fc.started = 1, fc.last_step = now;
        hos_log("free camera: starting at (%.1f %.1f %.1f)", eye[0], eye[1], eye[2]);
    }
    fc.driven[i].seen = fc.anchor_seen = now;
    /* (each driven component steps the flight by the time since the last step: the second of a frame moves little) */
    int height = 0;
    const uint64_t axes = hos_free_camera_input(&height);
    const int keys = (hos_key_down(0x21) ? 1 : 0) - (hos_key_down(0x22) ? 1 : 0);   /* (Page Up, Page Down) */
    const double mouse[2] = {fc.mouse[0], fc.mouse[1]};
    fc.mouse[0] = fc.mouse[1] = 0;
    const double dt = (double)(now - fc.last_step) * 1e-9;
    fc.last_step = now;
    const double was[3] = {fc.pos[0], fc.pos[1], fc.pos[2]}, yaw_was = fc.yaw, pitch_was = fc.pitch;
    hos_totk_free_step(&fc, dt, axes, keys ? keys : height, mouse, hos_key_down(0x11));
    double d[3], at[3];
    free_direction(&fc, d);
    for (int k = 0; k < 3; k++) at[k] = fc.pos[k] + d[k] * FREE_TARGET_M;
    hos_guest_copy(cam + 0x180, fc.pos, 24);
    hos_guest_copy(cam + 0x198, at, 24);
    /* (up + offset = +y, so the horizon stays level; all zero would skip the offset) */
    float up[3], offset[3];
    memcpy(up, GP(cam + 0x128), 12);
    offset[0] = -up[0], offset[1] = 1.0f - up[1], offset[2] = -up[2];
    if (offset[0] == 0 && offset[1] == 0 && offset[2] == 0) offset[1] = 1e-6f;
    hos_guest_copy(cam + 0x200, offset, 12);
    const int moved = was[0] != fc.pos[0] || was[1] != fc.pos[1] || was[2] != fc.pos[2] || yaw_was != fc.yaw ||
                      pitch_was != fc.pitch;
    const double pos[3] = {fc.pos[0], fc.pos[1], fc.pos[2]}, yaw = fc.yaw, pitch = fc.pitch;
    unlock();
    __atomic_store_n(&free_driven_ns, now, __ATOMIC_RELEASE);
    if (moved && hos_totk_camera_trace())
        hos_log("camera trace: free camera at (%.2f %.2f %.2f) yaw %.2f pitch %.2f degrees", pos[0], pos[1], pos[2],
                yaw * 180 / M_PI, pitch * 180 / M_PI);
    return 0;
}

/* ---- HOS_TOTK_CAMERA_TRACE=1: each turn the mouse makes, in the log, for the test runs ---- */
int hos_totk_camera_trace(void) {
    static int on = -1;
    if (on < 0) on = env_on("HOS_TOTK_CAMERA_TRACE");
    return on;
}
