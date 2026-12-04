"""TotK's fixes for its real-time step above 60 that fix/realtime2 added (host/totk_frame.c), with no game.

The climb factor (the site totk.climbFactor) must stay the game's at 60 fps and slower, in slow motion at 60 and with
the step off, and at 120 fps become TotK Recomp's fit g(u) = 0.66265 / u + 0.4982 + 0.0848 u (u the frame's 30 Hz
ratio, 0.25), at most 8.

Run with python -I -B tests/test_totk_highfps_fixes.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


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
static int hos_game_is_totk(void) { return 1; }
static int env_on_or(const char *name, int def) { (void)name; return def; }
static void hos_log(const char *format, ...) { (void)format; }
static int64_t hos_now_ns(void) { return 0; }
volatile uint32_t hos_frame_vsyncs_bits;
FIXES
static uint32_t bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
static float f32(uint64_t b) { float f; uint32_t w = (uint32_t)b; memcpy(&f, &w, 4); return f; }
static float shipping(float r) {   /* (the game's factor below r = 1: 1.272 + 1.189 (1 - r) in [1, 2]) */
    float v = 1.272f + 2.0f * 0.5945f * (1.0f - r);
    return v < 1.0f ? 1.0f : v > 2.0f ? 2.0f : v;
}
static float climb(float vsyncs, float r) {
    Ctx c = {0};
    hos_frame_vsyncs_bits = vsyncs > 0 ? bits(vsyncs) : 0;
    c.vreg[8][0] = bits(r);
    c.vreg[0][0] = bits(shipping(r)) | 0xdead00000000ull;
    hos_site_totk_climb(&c);
    return f32(c.vreg[0][0]);
}
static int near(float a, double b) { return fabs(a - b) < 1e-4; }
int main(void) {
    /* (the step off, 60 fps, 30 fps, slow motion at 60: the game's factor) */
    assert(climb(0, 0.25f) == shipping(0.25f));
    assert(climb(1.0f, 0.5f) == shipping(0.5f));
    assert(climb(2.0f, 1.0f) == shipping(1.0f));
    assert(climb(1.0f, 0.1f) == shipping(0.1f));
    /* (90 fps and up: the fit, higher than the flat 2) */
    assert(near(climb(0.5f, 0.25f), 0.66265 / 0.25 + 0.4982 + 0.0848 * 0.25));
    assert(climb(2.0f / 3.0f, 1.0f / 3.0f) > 2.0f);
    assert(near(climb(0.25f, 0.125f), 0.66265 / 0.125 + 0.4982 + 0.0848 * 0.125));
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_frame.c").read_text(encoding="utf-8")
    fixes = src[src.index("/* ---- fix/realtime2 ---- */"):]
    fixture = FIXTURE.replace("FIXES", fixes)
    with tempfile.TemporaryDirectory(prefix="totk-fixes-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: TotK's climb factor above 60")


if __name__ == "__main__":
    main()
