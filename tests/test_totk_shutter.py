"""The Tenbez Shrine launchers above 60 (host/totk_frame.c, the site totk.shutterSpeed), with no game.

The AINB node QueryBlackboardGetF32FromActorForOunce loads a blackboard float into s0; with its shouldUseOunceKey flag
set (the byte behind the node's +0x58) it is a launcher's SpeedForOunce, tuned at 60 fps. Above 60 (the real-time
step's frame under one vsync) the value must become value * fit(r) / fit(0.5), fit TotK Recomp's 1 + 0.065 (1 - r)^2
and r the frame's 30 Hz ratio: 1.0200 at 120, 1.0124 at 90, 1.0330 at 240. At 60, slower, with the step off, with the
flag clear or no flag pointer it stays the game's bit for bit, and HOS_TOTK_SHUTTER=0 leaves it alone at 120.

Run with python -I -B tests/test_totk_shutter.py [--cc clang].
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
static int switch_on = 1;
static int env_on_or(const char *name, int def) { (void)name; (void)def; return switch_on; }
static int logs;
static void hos_log(const char *format, ...) { (void)format; logs++; }
volatile uint32_t hos_frame_vsyncs_bits;
SHUTTER
static uint32_t bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }
static float f32(uint64_t b) { float f; uint32_t w = (uint32_t)b; memcpy(&f, &w, 4); return f; }
static uint8_t node[0x80], flag;
/* one evaluation: the frame in vsyncs (0 the step off), the value loaded; the value the node then outputs */
static float launch(float vsyncs, float value) {
    Ctx c = {0};
    hos_frame_vsyncs_bits = vsyncs > 0 ? bits(vsyncs) : 0;
    c.x[19] = (uintptr_t)node;
    c.vreg[0][0] = bits(value) | 0xdead00000000ull;
    hos_site_totk_shutter(&c);
    if (c.vreg[0][0] != (bits(value) | 0xdead00000000ull)) assert((c.vreg[0][0] >> 32) == 0 && c.vreg[0][1] == 0);
    return f32(c.vreg[0][0]);
}
static double fit(double r) { return 1 + 0.065 * (1 - r) * (1 - r); }
static int near(float a, double b) { return fabs(a - b) < 1e-5; }
int main(void) {
    uint64_t at = (uintptr_t)&flag;
    memcpy(node + 0x58, &at, 8);
    flag = 1;
    /* (60, 30, the step off: the game's value; the first reach logged once) */
    assert(launch(1.0f, 1.01f) == 1.01f);
    assert(logs == 1);
    assert(launch(2.0f, 1.01f) == 1.01f);
    assert(launch(0, 1.01f) == 1.01f);
    /* (above 60: the fit at the frame over the fit at 60) */
    assert(near(launch(0.5f, 1.01f), 1.01 * fit(0.25) / fit(0.5)));
    assert(fabs(launch(0.5f, 1.01f) / 1.01f - 1.0200) < 1e-4);
    assert(near(launch(2.0f / 3.0f, 1.01f), 1.01 * fit(1.0 / 3.0) / fit(0.5)));
    assert(near(launch(0.25f, 1.01f), 1.01 * fit(0.125) / fit(0.5)));
    assert(launch(0.5f, 1.01f) > launch(2.0f / 3.0f, 1.01f) && launch(0.25f, 1.01f) > launch(0.5f, 1.01f));
    assert(logs == 1);
    /* (the flag clear, no flag pointer, no node: the base key's value, untouched) */
    flag = 0;
    assert(launch(0.5f, 3.5f) == 3.5f);
    memset(node + 0x58, 0, 8);
    assert(launch(0.5f, 3.5f) == 3.5f);
    Ctx c = {0};
    hos_frame_vsyncs_bits = bits(0.5f);
    c.vreg[0][0] = bits(2.0f);
    hos_site_totk_shutter(&c);
    assert(f32(c.vreg[0][0]) == 2.0f);
    return 0;
}
'''

OFF = r'''
int main(void) {
    switch_on = 0;
    uint64_t at = (uintptr_t)&flag;
    memcpy(node + 0x58, &at, 8);
    flag = 1;
    assert(launch(0.5f, 1.01f) == 1.01f);   /* (HOS_TOTK_SHUTTER=0: the game's value at 120) */
    assert(logs == 0);
    return 0;
}
'''


def build_and_run(cc, src, tmp, name):
    source = Path(tmp) / f"{name}.c"
    exe = Path(tmp) / f"{name}.exe"
    source.write_text(src, encoding="utf-8")
    subprocess.run([cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                    str(source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_frame.c").read_text(encoding="utf-8")
    shutter = src[src.index("/* ---- fix/gameplay60 ---- */"):src.index("/* ---- fix/ports ---- */")]
    fixture = FIXTURE.replace("SHUTTER", shutter)
    off = fixture[:fixture.index("int main(void)")] + OFF
    with tempfile.TemporaryDirectory(prefix="totk-shutter-") as tmp:
        build_and_run(args.cc, fixture, tmp, "fixture")
        build_and_run(args.cc, off, tmp, "off")
    print("PASS: TotK's Tenbez Shrine launchers above 60")


if __name__ == "__main__":
    main()
