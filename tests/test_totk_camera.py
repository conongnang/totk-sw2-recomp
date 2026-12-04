"""TotK's direct mouse camera (host/totk_camera.c), with no game.

The mouse's turn must be proportional to its counts with no curve (the same degrees a count for a small and a large
motion), 0.08 degrees a count at sensitivity 1 times the sensitivity, its sign turned by the menu's Invert mouse rows and
not by the game's own inversion flags (which the game applies after the site: the mouse is pre-inverted against them),
and its linear stick share divided by the frame ratio. Through the sites' callbacks on a fake camera: the input update
adds the stick share and takes a sample; the free orbit's entry takes the mouse's share back out of the stored stick and
its final angles get the degrees once (a second call with the same sample turns nothing), the pitch clamped to the
orbit's limits and its persistent pitch and yaw moved with it; the aiming camera's stick loads give the pad's part and
its base loads the degrees; with Native off nothing changes; the activity flags count a mouse step as input.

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
static uint8_t input[0x600], orbit[0x200], stack[0x100], aim[0x200];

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

    /* Native off: the stick stays the pad's, the orbit is the game's */
    native = 0;
    c = input_step(0.3f, 0, 0, 200, 0);
    assert(near(s(&c, 9), 0.3));
    orbit_step_run(1, 2);
    assert(near(fat(stack, 0x34), 1.0) && near(fat(stack, 0x38), 2.0));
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
