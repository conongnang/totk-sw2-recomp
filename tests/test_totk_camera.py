"""TotK's direct mouse camera (host/totk_camera.c), with no game.

The mouse's turn must be proportional to its counts with no curve (the same degrees a count for a small and a large
motion), 0.08 degrees a count at sensitivity 1 times the sensitivity, its sign turned by the menu's Invert mouse rows and
not by the game's own inversion flags (which the game applies after the site: the mouse is pre-inverted against them),
and its linear stick share divided by the frame ratio. Through the sites' callbacks on a fake camera: the input update
adds the stick share and takes a sample; the free orbit's entry takes the mouse's share back out of the stored stick and
its final angles get the degrees once (a second call with the same sample turns nothing), the pitch clamped to the
orbit's limits and its persistent pitch and yaw moved with it; the aiming camera's stick loads give the pad's part and
its base loads the degrees; with Native off nothing changes; the activity flags count a mouse step as input.
Ultrahand's held object (totk.handInput): the mouse's share is HAND_PER_COUNT a count times the sensitivity over the
frame ratio, clamped, turned by the inversions as TotK Recomp's; while the manipulation controller runs the mouse is
taken even with the camera blocking input, the camera's stick untouched then, and the held object's x ([sp + 0x60]) and
y (s15) get the share once a sample. The orbit's distance state (totk.orbitState): the manual state 4 becomes the
automatic 3 only while the mouse holds the orbit with the pad at rest, ZR and R up, no lock-on, override or request. A horizontal shake of the mouse while it holds swings the right stick's side
(hos_totk_shake_step) and the camera's stick loads take the pad's x as 0 meanwhile.

Run with python -I -B tests/test_totk_camera.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between  # noqa: E402
from area_settings import HOS_SETTING_C  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; uint64_t vreg[32][2]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static void hos_guest_copy(uint64_t a, const void *src, uint64_t n) { memcpy(GP(a), src, n); }
#include "ENV_ON_H"
static int64_t clock_ns = 1000000000LL;
int64_t hos_now_ns(void) { return clock_ns; }
static void hos_log(const char *format, ...) { (void)format; }
static int native = 1, inv_x, inv_y;
int hos_game_is_totk(void) { return 1; }
int game_site_placed(const char *name) { (void)name; return 1; }
int setting_value(const char *field, int other) {
    if (!strcmp(field, "mouse_camera")) return native ? 1 : 0;
    if (!strcmp(field, "invert_mouse_horizontal")) return inv_x;
    if (!strcmp(field, "invert_mouse_vertical")) return inv_y;
    return other;
}
HOS_SETTING_H
static int32_t counts[2];
int hos_mouse_take(int32_t *dx, int32_t *dy) { *dx = *dy = 0; return 1; }
void hos_mouse_give_back(int32_t dx, int32_t dy) { (void)dx; (void)dy; }
int hos_mouse_cam_take(int32_t *dx, int32_t *dy) { *dx = counts[0], *dy = counts[1]; counts[0] = counts[1] = 0; return 1; }
static double sens = 1.0;
double hos_mouse_sensitivity(void) { return sens; }
volatile uint32_t hos_frame_vsyncs_bits;
int hos_totk_camera_trace(void);
CAMERA
static int near(float a, double b) { return fabs(a - b) < 1e-4; }
static float s(const Ctx *c, int n) { float f; uint32_t b = (uint32_t)c->vreg[n][0]; memcpy(&f, &b, 4); return f; }
static void set_s(Ctx *c, int n, float f) { uint32_t b; memcpy(&b, &f, 4); c->vreg[n][0] = b; }
static float fat(const uint8_t *p, int off) { float f; memcpy(&f, p + off, 4); return f; }
static void fset(uint8_t *p, int off, float f) { memcpy(p + off, &f, 4); }
static uint8_t input[0x600], orbit[0x200], stack[0x100], aim[0x200], hand_stack[0x100];
/* one run of Ultrahand's manipulation input (totk.handInput): x at [sp + 0x60], y in s15; the result in out[2] */
static void hand_step(float x, float y, float out[2]) {
    Ctx c = {0};
    c.x[19] = 0x1234, c.x[31] = (uintptr_t)hand_stack;
    fset(hand_stack, 0x60, x), set_s(&c, 15, y);
    hos_site_totk_hand_input(&c);
    out[0] = fat(hand_stack, 0x60), out[1] = s(&c, 15);
}

/* one camera input step: the pad's processed stick (x, y), the game's flags, the mouse's counts */
static Ctx input_step(float x, float y, uint32_t flags, int32_t dx, int32_t dy) {
    Ctx c = {0};
    c.x[20] = (uintptr_t)input, c.x[21] = flags;
    set_s(&c, 9, x), set_s(&c, 10, y);
    counts[0] = dx, counts[1] = dy;
    clock_ns += 16666667;
    hos_site_totk_camera_input(&c);
    fset(input, 0x420, s(&c, 9)), fset(input, 0x424, s(&c, 10));   /* (the game's stores after the site) */
    return c;
}
/* the free orbit's distance state choice (totk.orbitState): the state it stores */
static uint32_t orbit_state(uint32_t state) {
    Ctx c = {0};
    c.x[20] = (uintptr_t)orbit, c.x[10] = state;
    hos_site_totk_orbit_state(&c);
    return (uint32_t)c.x[10];
}
/* the free orbit's step: its entry, then its final angles (pitch, yaw) on the stack */
static void orbit_step_run(float pitch, float yaw) {
    Ctx c = {0};
    c.x[0] = (uintptr_t)orbit;
    hos_site_totk_orbit_begin(&c);
    fset(stack, 0x34, pitch), fset(stack, 0x38, yaw);
    c.x[20] = (uintptr_t)orbit, c.x[31] = (uintptr_t)stack;
    hos_site_totk_orbit_angles(&c);
}
int main(void) {
    float angle[2], stick[2];
    /* (proportional: the same degrees a count for 1 count and 1000) */
    hos_totk_mouse_turn(1, 0, 1.0f, 0.5f, 0, 0, 0, angle, stick);
    assert(near(angle[0], -0.08) && angle[1] == 0);
    const float one = stick[0];
    hos_totk_mouse_turn(1000, -500, 1.0f, 0.5f, 0, 0, 0, angle, stick);
    assert(near(angle[0], -80.0) && near(angle[1], -40.0) && near(stick[0], 1000 * one));
    /* (sensitivity scales it; the stick share is divided by the frame ratio) */
    hos_totk_mouse_turn(10, 0, 2.5f, 0.25f, 0, 0, 0, angle, stick);
    assert(near(angle[0], -2.0) && near(stick[0], 10 * one * 2.5 * 2));
    /* (the menu's inversion turns the mouse around; the game's flags are undone in advance) */
    hos_totk_mouse_turn(10, 10, 1.0f, 0.5f, 0, 1, 1, angle, stick);
    assert(near(angle[0], 0.8) && near(angle[1], -0.8));
    hos_totk_mouse_turn(10, 10, 1.0f, 0.5f, 6, 0, 0, angle, stick);
    assert(near(angle[0], 0.8) && near(angle[1], -0.8) && stick[0] < 0 && stick[1] > 0);

    /* the free orbit: its input object, pitch limits -60..70, persistent pitch 10 (offset 0), yaw 30 */
    memcpy(orbit + 0x20, &(uint64_t){(uintptr_t)input}, 8);
    fset(orbit, 0xf8, -60), fset(orbit, 0xfc, 70), fset(orbit, 0x88, 1), fset(orbit, 0x10c, 0);
    fset(orbit, 0x108, 10), fset(orbit, 0x120, 30);
    /* (the pad at 0.25 x with the mouse 50 counts right, 25 down: the stored stick has the mouse's share) */
    Ctx c = input_step(0.25f, 0, 0, 50, 25);
    assert(s(&c, 9) > 0.25f && s(&c, 10) < 0);
    orbit_step_run(10, 30);
    assert(near(fat(input, 0x420), 0.25) && fat(input, 0x424) == 0);   /* (the mouse's share taken back out) */
    assert(near(fat(stack, 0x38), 30 - 4.0) && near(fat(stack, 0x34), 10 + 2.0));
    assert(near(fat(orbit, 0x120), 26.0) && near(fat(orbit, 0x108), 12.0));
    /* (the same sample again turns nothing; the held pitch is put back over the game's) */
    orbit_step_run(5, 26);
    assert(near(fat(stack, 0x38), 26.0) && near(fat(stack, 0x34), 12.0));
    /* (a large move down stops at the orbit's limit) */
    input_step(0, 0, 0, 0, 1000);
    orbit_step_run(12, 26);
    assert(near(fat(stack, 0x34), 70.0));
    /* (a pad's vertical input gives the pitch back to the game) */
    input_step(0, 0.5f, 0, 0, 0);
    orbit_step_run(33, 26);
    assert(near(fat(stack, 0x34), 33.0));

    /* the aiming camera: stick y, pitch, stick x, yaw */
    c = input_step(0.1f, -0.2f, 0, -100, 50);
    Ctx a = {0};
    a.x[19] = (uintptr_t)aim, a.x[22] = (uintptr_t)input;
    set_s(&a, 1, fat(input, 0x424)); hos_site_totk_aim_stick_y(&a); assert(near(s(&a, 1), -0.2));
    set_s(&a, 1, 5.0f); hos_site_totk_aim_pitch(&a); assert(near(s(&a, 1), 5.0 + 4.0));
    set_s(&a, 1, fat(input, 0x420)); hos_site_totk_aim_stick_x(&a); assert(near(s(&a, 1), 0.1));
    set_s(&a, 1, 90.0f); hos_site_totk_aim_yaw(&a); assert(near(s(&a, 1), 90.0 + 8.0));
    /* (once a sample: a second pair of loads with it keeps the game's values... the stick is the pad's, the base its own) */
    set_s(&a, 1, fat(input, 0x420)); hos_site_totk_aim_stick_x(&a);
    set_s(&a, 1, 90.0f); hos_site_totk_aim_yaw(&a); assert(near(s(&a, 1), 90.0));

    /* the Purah Pad camera: the stick in s11, its input object in x21 */
    c = input_step(0, 0.3f, 0, 25, 0);
    Ctx f = {0};
    f.x[19] = (uintptr_t)aim + 0x100, f.x[21] = (uintptr_t)input;
    set_s(&f, 11, fat(input, 0x424)); hos_site_totk_finder_stick_y(&f); assert(near(s(&f, 11), 0.3));
    set_s(&f, 1, 10.0f); hos_site_totk_finder_pitch(&f); assert(near(s(&f, 1), 10.0));   /* (no vertical motion) */
    set_s(&f, 11, fat(input, 0x420)); hos_site_totk_finder_stick_x(&f); assert(near(s(&f, 11), 0.0));
    set_s(&f, 1, 0.0f); hos_site_totk_finder_yaw(&f); assert(near(s(&f, 1), -2.0));

    /* the activity flags: a mouse step is input (bits 0 and 4 set, 3 and 5 clear) */
    c = input_step(0, 0, 0, 3, 0);
    c.x[8] = 0x28;
    hos_site_totk_camera_activity(&c);
    assert(c.x[8] == 0x11);
    c = input_step(0, 0, 0, 0, 0);
    c.x[8] = 0x28;
    hos_site_totk_camera_activity(&c);
    assert(c.x[8] == 0x28);

    /* Ultrahand's share: 0.03 a count (x twice that) at sensitivity 1 over the frame ratio 0.5, y up for the mouse up */
    float motion[2];
    hos_totk_mouse_hand(10, 20, 1.0f, 0.5f, 0, 0, 0, motion);
    assert(near(motion[0], 1.2) && near(motion[1], -1.2));
    hos_totk_mouse_hand(10, 20, 2.0f, 1.0f, 0, 1, 0, motion);
    assert(near(motion[0], -1.2) && near(motion[1], -1.2));
    hos_totk_mouse_hand(10, 20, 1.0f, 0.5f, 6, 0, 0, motion);   /* (the game's inversion flags turn it, as TotK Recomp's) */
    assert(near(motion[0], -1.2) && near(motion[1], 1.2));
    hos_totk_mouse_hand(10000, -10000, 1.0f, 0.5f, 0, 0, 0, motion);   /* (at most 3 full tilts a step) */
    assert(near(motion[0], 3.0) && near(motion[1], 3.0));
    hos_totk_mouse_hand(10, 10, 1.0f, 0.0f, 0, 0, 0, motion);
    assert(motion[0] == 0 && motion[1] == 0);

    /* the held object: the controller ran (hand active), then a step with the camera blocking input (flags bit 0) */
    float held[2];
    hand_step(0, 0, held);
    c = input_step(0.1f, 0.2f, 1, 0, -30);   /* (the mouse 30 counts up) */
    assert(near(s(&c, 9), 0.1) && near(s(&c, 10), 0.2));   /* (the camera's stick untouched while it blocks input) */
    assert(hos_totk_mouse_native(0) == 1);   /* (the mouse is still the camera input's, not the right stick's) */
    hand_step(0.25f, -0.5f, held);
    assert(near(held[0], 0.25) && near(held[1], -0.5 + 1.8));
    hand_step(0.25f, -0.5f, held);   /* (once a sample) */
    assert(near(held[0], 0.25) && near(held[1], -0.5));
    /* (the camera accepting input too: its stick gets the share as well, the object its own) */
    c = input_step(0, 0, 0, 20, 0);
    assert(s(&c, 9) > 0);
    hand_step(0, 0, held);
    assert(near(held[0], 2.4) && held[1] == 0);
    /* (a stale sample moves nothing) */
    input_step(0, 0, 0, 20, 0);
    clock_ns += 200000000LL;
    hand_step(0, 0, held);
    assert(held[0] == 0 && held[1] == 0);
    /* (without the controller for 150 ms a blocked camera leaves the mouse to the right stick again) */
    input_step(0, 0, 1, 0, 0);
    clock_ns += 200000000LL;
    input_step(0, 0, 1, 0, 0);
    assert(hos_totk_mouse_native(0) == -1);

    /* the shake: swings of 12.5 degrees (one step of 156 counts) back and forth; the stick follows from the second
       reversal, each side held at least 66 ms, neutral once the mouse rests, over after 150 ms without motion */
    MouseShake sh = {0};
    int64_t t = 0;
    assert(hos_totk_shake_step(&sh, 12.5f, t) == 0);
    assert(hos_totk_shake_step(&sh, -12.5f, t += 33000000) == 0);   /* (a first reversal) */
    assert(hos_totk_shake_step(&sh, 12.5f, t += 33000000) == 1);    /* (the second: the stick follows) */
    assert(hos_totk_shake_step(&sh, -12.5f, t += 33000000) == 1);   /* (the side is read for 66 ms first) */
    assert(hos_totk_shake_step(&sh, -12.5f, t += 40000000) == -1);
    assert(hos_totk_shake_step(&sh, 0, t += 70000000) == 0);        /* (the mouse rests: neutral) */
    hos_totk_shake_step(&sh, 0, t += 200000000);
    assert(sh.turns == 0);                                          /* (over) */
    /* (short swings or a slow turn do not shake) */
    sh = (MouseShake){0}, t = 0;
    for (int i = 0; i < 8; i++) assert(hos_totk_shake_step(&sh, i & 1 ? -4.0f : 4.0f, t += 33000000) == 0);
    sh = (MouseShake){0}, t = 0;
    for (int i = 0; i < 6; i++) assert(hos_totk_shake_step(&sh, i & 1 ? -12.5f : 12.5f, t += 400000000) == 0);

    /* (through the camera input: shaking while the object is held puts a side on the stick, the pad's x 0 at the
       ability camera's stick load) */
    hand_step(0, 0, held);
    int side = 0;
    for (int i = 0; i < 3; i++) {
        c = input_step(0.5f, 0, 0, i & 1 ? -156 : 156, 0);
        hand_step(0, 0, held);
        side = hos_totk_mouse_shake();
    }
    assert(side == 1);
    Ctx b = {0};
    b.x[19] = (uintptr_t)aim + 0x80, b.x[23] = (uintptr_t)input;
    set_s(&b, 8, fat(input, 0x420)); hos_site_totk_ability_stick_x(&b); assert(near(s(&b, 8), 0.0));
    /* (the controller no longer runs: no side) */
    clock_ns += 200000000LL;
    input_step(0, 0, 0, 0, 0);
    assert(hos_totk_mouse_shake() == 0);

    /* the orbit's distance state (totk.orbitState): the manual state 4 becomes the automatic 3 while the mouse holds the
       orbit's pitch, the pad's stick at rest, ZR and R up, no lock-on or override and nothing asked at +0x188 */
    memset(input + 0x148, 0, 8), input[0x15c] = 0;
    input_step(0, 0, 0, 10, 0);
    orbit_step_run(5, 26);   /* (the mouse turns the orbit: it holds its pitch) */
    assert(orbit_state(4) == 3);
    assert(orbit_state(2) == 2 && orbit_state(3) == 3 && orbit_state(5) == 5);   /* (only the manual state) */
    memcpy(orbit + 0x188, &(uint32_t){1}, 4);
    assert(orbit_state(4) == 4);   /* (the orbit asked for a state itself) */
    memset(orbit + 0x188, 0, 4);
    hos_totk_aim_buttons(1);
    assert(orbit_state(4) == 4);   /* (ZR or R held) */
    hos_totk_aim_buttons(0);
    input[0x148] = 0x20;
    assert(orbit_state(4) == 4);   /* (a lock-on drives the camera) */
    input[0x148] = 0, input[0x15c] = 0x40;
    assert(orbit_state(4) == 4);   /* (an override, aiming, drives it) */
    input[0x15c] = 0;
    assert(orbit_state(4) == 3);
    input_step(0.3f, 0, 0, 0, 0);
    assert(orbit_state(4) == 4);   /* (the pad's stick moves: the game's integrators are in use) */
    input_step(0, 0, 0, 0, 0);
    assert(orbit_state(4) == 3);
    clock_ns += 200000000LL;
    assert(orbit_state(4) == 4);   /* (no fresh camera input step) */
    input_step(0, 0, 1, 0, 0);
    assert(orbit_state(4) == 4);   /* (the camera blocks input) */
    input_step(0, 0.5f, 0, 0, 0);
    orbit_step_run(5, 26);         /* (the pad's vertical input gives the pitch back to the game) */
    input_step(0, 0, 0, 0, 0);
    assert(orbit_state(4) == 4);   /* (the mouse no longer holds the orbit) */
    input_step(0, 0, 0, 10, 0);
    orbit_step_run(5, 26);
    assert(orbit_state(4) == 3);

    /* Native off: the stick stays the pad's, the orbit is the game's */
    native = 0;
    c = input_step(0.3f, 0, 0, 200, 0);
    assert(near(s(&c, 9), 0.3));
    orbit_step_run(1, 2);
    assert(near(fat(stack, 0x34), 1.0) && near(fat(stack, 0x38), 2.0));
    input_step(0, 0, 0, 10, 0);
    orbit_step_run(5, 26);
    assert(orbit_state(4) == 4);   /* (Native off: the game's state) */
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_camera.c").read_text(encoding="utf-8")
    camera = between(src, "#define DEG_PER_COUNT", "/* ---- HOS_TOTK_CAMERA_TRACE=1")
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("HOS_SETTING_H", HOS_SETTING_C).replace("CAMERA", camera)
               + "int hos_totk_camera_trace(void) { return 0; }\n")
    with tempfile.TemporaryDirectory(prefix="totk-camera-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: TotK's direct mouse camera")


if __name__ == "__main__":
    main()
