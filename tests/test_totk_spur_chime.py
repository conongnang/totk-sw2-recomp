"""The horse gauge's recovery chime at any frame rate (host/totk_frame.c, the site totk.spurChime), with no game.

The gauge's update starts a recovering spur's animation on every frame until its last one, and a start whose animation is
at integer frame 0 plays the chime. The fixture runs the game's own steps (the start stores the speed and counts a chime
at frame 0, the animation then advances by speed * step, a reset zeroes both) around the callback: one chime a recovery
at 30, 60, 90, 120 and 240 fps and with steps just under 1, a second one after a reset, every start from frame 1 on kept,
and the game's own count (2 at 60, 4 at 120) with HOS_TOTK_SPUR_CHIME=0.

Run with python -I -B tests/test_totk_spur_chime.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile


RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef struct { uint64_t x[32]; uint64_t vreg[32][2]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static int hos_game_is_totk(void) { return 1; }
static int env_on_or(const char *name, int def) { (void)name; (void)def; return SWITCH; }
SPUR
static uint8_t icon[0x20], animation[0x60];
static float get(int at) { float f; memcpy(&f, animation + at, 4); return f; }
static void set(int at, float f) { memcpy(animation + at, &f, 4); }
static int late;   /* (the starts from frame 1 on) */
static int recover(float step) {   /* (one recovery of a 10-frame animation, from its reset: the chimes) */
    int chimes = 0;
    late = 0;
    set(0x20, 0), set(0x50, 0);
    for (int guard = 0; get(0x20) < 10.0f; guard++) {
        assert(guard < 10000);
        Ctx c = {0};
        const float frame = get(0x20);
        c.x[8] = (uintptr_t)icon;
        memcpy(&c.vreg[9][0], &frame, 4);
        c.vreg[9][0] |= 0xdead00000000ull;   /* (only s9 is the frame) */
        if (!hos_site_totk_spur_chime(&c)) {
            set(0x50, 1.0f);
            if ((int)frame == 0) chimes++;
            else late++;
        }
        const float next = frame + get(0x50) * step;
        set(0x20, next < 10.0f ? next : 10.0f);
    }
    return chimes;
}
int main(void) {
    const uint64_t at = (uintptr_t)animation;
    memcpy(icon + 0x18, &at, 8);
#if SWITCH
    const float steps[] = {1.0f, 0.999f, 0.5f, 0.4999f, 1.0f / 3, 0.25f, 0.125f};
    for (unsigned i = 0; i < sizeof steps / sizeof *steps; i++) {
        assert(recover(steps[i]) == 1);
        assert(recover(steps[i]) == 1);   /* (again, after its reset) */
    }
    recover(0.5f);
    assert(late == 18);   /* (frames 1 to 9.5: started as the game does) */
    Ctx c = {0};
    assert(!hos_site_totk_spur_chime(&c));   /* (no icon) */
    memset(icon + 0x18, 0, 8);
    c.x[8] = (uintptr_t)icon;
    assert(!hos_site_totk_spur_chime(&c));   /* (no animation) */
#else
    assert(recover(1.0f) == 1 && late == 9 && recover(0.5f) == 2 && recover(0.25f) == 4);
#endif
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_frame.c").read_text(encoding="utf-8")
    spur = src[src.index("int hos_site_totk_spur_chime("):]
    spur = spur[:spur.index("\n}\n") + 3]
    with tempfile.TemporaryDirectory(prefix="totk-spur-") as tmp:
        for on in (1, 0):
            source, exe = Path(tmp) / f"spur{on}.c", Path(tmp) / f"spur{on}.exe"
            source.write_text(FIXTURE.replace("SPUR\n", spur).replace("SWITCH", str(on)), encoding="utf-8")
            subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            "-Wno-unused-variable", str(source), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
    print("PASS: the horse gauge's recovery chime plays once a spur at any frame rate")


if __name__ == "__main__":
    main()
