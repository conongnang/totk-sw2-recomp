"""TotK's field of view (sites totk.cameraFov and totk.cameraFovSetup, host/totk_display.c), with no game.

TotK's camera component holds the vertical view angle at +0x13c. Its update (f_80700120) and its setup (f_80c5d3c4) load
it into s0, then store s0 as sead's projection angle (+0xa0) and the sine, cosine and tangent of its half (+0xa4..+0xac).
Both sites multiply s0 right after the load, so everything read from the projection has the changed angle, and the
component's own angle stays the game's (a second update never scales twice).

This checks the rows (TotK's build only, after the load, the words of the load and of the half angle's fmul), and the
callback and the present's poll compiled against fakes: the slider's percent is s0's factor while the game runs, a value
outside 50..150 or no such row is the game's own view (what every value read as while the row's mod failed its start:
GitHub issue 19), HOS_TOTK_FOV goes over the slider, Vert+ multiplies, and each change is logged once. That the mod
starts in TotK and keeps its row is game/mods/fov/test's.

Run with python -I -B tests/test_totk_fov.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile
import tomllib

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]
CALLBACK = "hos_site_totk_fov"
FMUL_S8_S0_S1 = 0x1E210808
SITES = {
    "totk.cameraFov": ("f_80700120", 0x5F0, 0xBD413E60),        # ldr s0, [x19, #0x13c]
    "totk.cameraFovSetup": ("f_80c5d3c4", 0x174, 0xBD4066C0),   # ldr s0, [x22, #0x64] (x22: the component + 0xd8)
}

FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; uint64_t vreg[32][2]; } Ctx;
enum { HOS_OPT_GAME_SCENE, HOS_OPT_GAME_PICTURE, HOS_OPT_GAME_SCENE_AUTO };
static struct { int on; uint32_t pw, ph, sw, sh; float vert_plus; int scene_pct; } P = {1, 2560, 1440, 1920, 1080, 1, 0};
static int row, forced, logged;
static void rx_option_set(int id, int value) { (void)id, (void)value; }
static int env_int(const char *name, int other) { return !strcmp(name, "HOS_TOTK_FOV") && forced ? forced : other; }
static int game_setting_get(const char *key) { assert(!strcmp(key, "field_of_view")); return row; }
static void hos_log(const char *fmt, ...) { (void)fmt; logged++; }

CODE

/* s0 after the site, the game having loaded `angle`, with the slider at `percent` for half a second of presents */
static float drawn(float angle, int percent) {
    row = percent;
    for (int i = 0; i < 30; i++) hos_totk_display_presented();
    Ctx c;
    memset(&c, 0xff, sizeof c);
    c.vreg[0][0] = 0, c.vreg[0][1] = 0;   /* (the scalar load cleared the rest) */
    memcpy(&c.vreg[0][0], &angle, 4);
    assert(hos_site_totk_fov(&c) == 0);
    assert(c.vreg[0][0] >> 32 == 0 && c.vreg[0][1] == 0 && c.vreg[1][0] == UINT64_MAX && c.x[0] == UINT64_MAX);
    float v;
    memcpy(&v, &c.vreg[0][0], 4);
    return v;
}
#define NEAR(a, b) assert(fabsf((a) - (b)) < 1e-6f)

int main(void) {
    const float v = 0.8936f;   /* (51.2 degrees) */
    assert(drawn(v, 100) == v);
    assert(logged == 1);
    NEAR(drawn(v, 130), v * 1.3f);      /* (changed while the game runs) */
    assert(logged == 2);
    NEAR(drawn(v, 130), v * 1.3f);
    assert(logged == 2);
    NEAR(drawn(v, 150), v * 1.5f);
    NEAR(drawn(v, 50), v * 0.5f);
    assert(drawn(v, 0) == v);           /* (no such row) */
    assert(drawn(v, 49) == v && drawn(v, 151) == v);
    forced = 150;
    NEAR(drawn(v, 60), v * 1.5f);
    forced = 0;
    P.vert_plus = 1.25f;
    NEAR(drawn(v, 120), v * 1.2f * 1.25f);
    NEAR(drawn(v, 100), v * 1.25f);
    P.on = 0;                            /* (HOS_TOTK_DISPLAY=0: nothing is read any more) */
    const int before = logged;
    (void)drawn(v, 70);
    assert(logged == before);
    return 0;
}
'''


def part(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


def check_rows():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    for name, (fn, offset, load) in SITES.items():
        (row,) = [s for s in table["site"] if s["name"] == name]
        assert row["builds"] == {"6fc84352": {"fn": fn, "offset": offset}}, name
        assert (row["engine"], row["at"], row["args"]) == (CALLBACK, "after", ["s0:f32:angle"]), name
        assert row["signature_offset"] == offset, name
        assert [int(w, 16) for w in row["signature"].split()] == [load, FMUL_S8_S0_S1], name
    engine = (ROOT / "game/crates/game-core/src/engine.rs").read_text(encoding="utf-8")
    for name in SITES:
        assert f'"{name}"' in engine, f"the engine installs no callback on {name}"


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--cc", default="clang")
    args = p.parse_args()
    check_rows()
    source = (ROOT / "host/totk_display.c").read_text(encoding="utf-8")
    code = "\n".join([
        part(source, "static volatile uint32_t fov_bits", "\n"),
        part(source, "void hos_totk_display_presented(void) {", "static inline uint64_t size_word"),
        part(source, "static inline float sreg", "/* (the site totk.canvasSize"),
        part(source, "int hos_site_totk_fov(Ctx *c) {", "/* A map view bound"),
    ])
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp, "fov.c"), Path(tmp, "fov.exe")
        src.write_text(FIXTURE.replace("CODE", code), encoding="utf-8")
        subprocess.run([args.cc, "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-function", str(src), "-o", str(exe), "-lm"],
                       check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: TotK's camera takes the Field of view row's percent at both sites, live")


if __name__ == "__main__":
    main()
