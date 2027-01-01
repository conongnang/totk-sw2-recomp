"""TotK's scene at the Render resolution's share of a large picture and its dynamic resolution held at 100 % (sites
totk.sceneLimit and totk.dynresScale, host/totk_dynres.c), with no game.

TotK's renderer draws its scene at the smaller of the picture and a scene buffer that is 2560x1440 at any picture
(f_806db348), so a 4K picture's 3D was 2560x1440 scaled up. Its dynamic resolution controller (f_806d8580) returns its
tier's scale through `mov w9, w23` at its one epilogue; below 100 % the game scales the scene with a copy instead of its
FXAA. This checks both sites' rows (TotK's build only, the signatures the instructions' words), that the engine, the
Rust bindings, the C header, the owners' list and the switch list name them, and the callbacks compiled against fakes:
a 0.9 or 0.8 tier gives 1.0 in w9, 1.0 stays 1.0, a tier change is logged; the 2560x1440 buffer becomes the wanted
3840x2160 or 2880x1620 scene, a smaller wanted scene (632x360 of 1080p) is
drawn at its size, and Auto's on an integrated GPU alone; with HOS_TOTK_FIXRES=0,
HOS_TOTK_SCENE_LIMIT=0 or in another game the game's values go through.

Run with python -I -B tests/test_totk_dynres.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile
import tomllib

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

NAME, CALLBACK, FN, OFFSET = "totk.dynresScale", "hos_site_totk_dynres", "f_806d8580", 0x60C
MOV_W9_W23 = 0x2A1703E9   # (orr w9, wzr, w23)
ORR_X0_X8_X9 = 0xAA090100
LIMIT, LIMIT_CALLBACK, LIMIT_FN, LIMIT_OFFSET = "totk.sceneLimit", "hos_site_totk_scene_limit", "f_806db348", 0xC0
CMP_W9_W12 = 0x6B0C013F

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static int totk = 1;
static const char *fixres_env, *limit_env;
static char *fake_getenv(const char *name) {
    if (!strcmp(name, "HOS_TOTK_FIXRES")) return (char *)fixres_env;
    if (!strcmp(name, "HOS_TOTK_SCENE_LIMIT")) return (char *)limit_env;
    return NULL;
}
#define getenv fake_getenv
#include "ENV_ON_H"
#undef getenv
static int hos_game_is_totk(void) { return totk; }
static int logged;
static void hos_log(const char *fmt, ...) { (void)fmt; logged++; }
static uint32_t want_w = 3840, want_h = 2160;
int hos_totk_display_on(void) { return 1; }
static int scene_auto, integrated, renderer = 1;
int hos_totk_scene_auto(void) { return scene_auto; }
enum { LS_CAP_LAPTOP = 1u << 19 };
typedef struct { uint32_t has; } LsCapabilities;
int rx_capabilities(LsCapabilities *out) { out->has = integrated ? LS_CAP_LAPTOP : 0; return renderer; }
void hos_totk_scene_now(uint32_t *w, uint32_t *h) { *w = want_w, *h = want_h; }

CALLBACKS

static _Alignas(16) uint8_t controller[0x200];
static uint32_t bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }

/* the controller's epilogue with the tier `id` of scale `scale` in w9 (and w23); w9 after the site */
static uint32_t epilogue(int32_t id, float scale) {
    Ctx c;
    memset(&c, 0, sizeof c);
    memcpy(controller + 0x134, &id, 4);
    c.x[19] = (uint64_t)(uintptr_t)controller;
    c.x[23] = c.x[9] = bits(scale);
    assert(hos_site_totk_dynres(&c) == 0);
    assert(c.x[23] == bits(scale));   /* (only w9, the result's low word, changes) */
    assert((c.x[9] >> 32) == 0);
    return (uint32_t)c.x[9];
}

/* the render size's site with the picture pw x ph and the buffer bw x bh; the buffer after it in *w, *h */
static void render_size(uint32_t pw, uint32_t ph, uint32_t bw, uint32_t bh, uint32_t *w, uint32_t *h) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[9] = pw, c.x[10] = ph, c.x[12] = bw, c.x[11] = bh;
    assert(hos_site_totk_scene_limit(&c) == 0);
    assert(c.x[9] == pw && c.x[10] == ph);   /* (the picture stays) */
    *w = (uint32_t)c.x[12], *h = (uint32_t)c.x[11];
}

int main(int argc, char **argv) {
    const char *mode = argv[1];
    if (!strcmp(mode, "off")) fixres_env = "0", limit_env = "0";
    if (!strcmp(mode, "oot")) totk = 0;
    const int held = !strcmp(mode, "on");
    uint32_t w, h;
    render_size(3840, 2160, 2560, 1440, &w, &h);
    assert(held ? w == 3840 && h == 2160 : w == 2560 && h == 1440);   /* (the 4K picture's scene at 100 %) */
    want_w = 2880, want_h = 1620;
    render_size(3840, 2160, 2560, 1440, &w, &h);
    assert(held ? w == 2880 && h == 1620 : w == 2560 && h == 1440);   /* (Auto's 3/4 of a 4K picture) */
    want_w = 1920, want_h = 1080;
    render_size(3840, 2160, 2560, 1440, &w, &h);
    assert(held ? w == 1920 && h == 1080 : w == 2560 && h == 1440);   /* (50 % of a 4K picture: smaller than the buffer) */
    want_w = 632, want_h = 360;
    render_size(1920, 1080, 2560, 1440, &w, &h);
    assert(held ? w == 632 && h == 360 : w == 2560 && h == 1440);     /* (33 % of 1080p was drawn at 1920x1080: issue 41) */
    scene_auto = 1, renderer = 0, integrated = !strcmp(mode, "on") && argc > 2;
    want_w = 1440, want_h = 810;
    render_size(1920, 1080, 2560, 1440, &w, &h);
    assert(w == 2560 && h == 1440);                                     /* (Auto, the renderer not there yet) */
    renderer = 1;
    render_size(1920, 1080, 2560, 1440, &w, &h);
    assert(integrated ? w == 1440 && h == 810 : w == 2560 && h == 1440);   /* (Auto: 3/4 on an integrated GPU alone) */
    want_w = 2880, want_h = 1620;
    render_size(3840, 2160, 2560, 1440, &w, &h);
    assert(held ? w == 2880 && h == 1620 : w == 2560 && h == 1440);   /* (Auto at 4K: raised on any GPU) */
    scene_auto = 0, want_w = 1920, want_h = 1080;
    render_size(2560, 1440, 1280, 720, &w, &h);
    assert(held ? w == 1920 && h == 1080 : w == 1280 && h == 720);
    want_w = 2560, want_h = 1440;
    render_size(2560, 1440, 2560, 1440, &w, &h);
    assert(w == 2560 && h == 1440);                                     /* (the game's own picture: nothing to raise) */
    totk_scene_limit(2560, 1440, 0, 0, 1, &w, &h);
    assert(w == 2560 && h == 1440);
    assert(epilogue(0, 1.0f) == bits(1.0f));
    const int before = logged;
    assert(epilogue(1, 0.9f) == (held ? bits(1.0f) : bits(0.9f)));
    assert(epilogue(2, 0.8f) == (held ? bits(1.0f) : bits(0.8f)));
    assert(epilogue(2, 0.8f) == (held ? bits(1.0f) : bits(0.8f)));
    assert(epilogue(0, 1.0f) == bits(1.0f));
    if (totk) assert(logged >= before + 3);   /* (each change of the game's tier is logged) */
    assert(totk_dynres_held() == held);
    assert(totk_dynres_scale(bits(0.85f), 1) == bits(1.0f) && totk_dynres_scale(bits(0.85f), 0) == bits(0.85f));
    return 0;
}
'''


def check_limit_row(table):
    rows = [s for s in table["site"] if s["name"] == LIMIT]
    assert len(rows) == 1, f"one {LIMIT} row"
    row = rows[0]
    assert row["at"] == "before" and row["engine"] == LIMIT_CALLBACK and row["thread"] == "worker", row
    assert row["args"] == ["w9:u32:pictureW", "w10:u32:pictureH", "w12:u32:bufferW", "w11:u32:bufferH"], row
    assert list(row["builds"]) == ["6fc84352"], "TotK's build alone"
    assert row["builds"]["6fc84352"] == {"fn": LIMIT_FN, "offset": LIMIT_OFFSET}, row["builds"]
    words = [int(w, 16) for w in row["signature"].split()]
    k = (LIMIT_OFFSET - row["signature_offset"]) // 4
    assert 0 <= k < len(words) and words[k] == CMP_W9_W12, f"{LIMIT}: the site is before cmp w9, w12"
    assert words[0] == 0x29462D6C, f"{LIMIT}: the signature starts at ldp w12, w11, [x11, #0x30] (the buffer's size)"
    short = LIMIT_CALLBACK.removeprefix("hos_site_")
    for path, text in (("game/crates/game-core/src/engine.rs", f'site: "{LIMIT}"'),
                       ("game/crates/host-sys/src/sites.rs", f"{short} => {LIMIT_CALLBACK};"),
                       ("game/crates/host-sys/src/ffi.rs", f"pub fn {LIMIT_CALLBACK}(c: *mut Ctx) -> c_int;"),
                       ("host/game_host.h", f"int {LIMIT_CALLBACK}(Ctx *c);"),
                       ("builder/crates/sites/tests/site_owners.txt", f"{LIMIT}\tcore"),
                       ("gpu/vk/switches.def", "SW(HOS_TOTK_SCENE_LIMIT, kill, bool,")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def check_rows():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    check_limit_row(table)
    rows = [s for s in table["site"] if s["name"] == NAME]
    assert len(rows) == 1, f"one {NAME} row"
    row = rows[0]
    assert row["at"] == "after" and row["engine"] == CALLBACK and row["thread"] == "worker", row
    assert row["args"] == ["w9:u32:scale", "x19:ptr:controller"], row
    builds = row["builds"]
    assert list(builds) == ["6fc84352"], "TotK's build alone"
    assert builds["6fc84352"] == {"fn": FN, "offset": OFFSET}, builds
    # The site is after the epilogue's `mov w9, w23`, and `orr x0, x8, x9` follows it (with the restore between)
    words = [int(w, 16) for w in row["signature"].split()]
    k = (OFFSET - row["signature_offset"]) // 4
    assert 0 <= k and k + 2 < len(words), "the signature covers the epilogue"
    assert words[k] == MOV_W9_W23, f"{NAME}: the site is after mov w9, w23"
    assert words[k + 2] == ORR_X0_X8_X9, f"{NAME}: orr x0, x8, x9 returns w9"
    short = CALLBACK.removeprefix("hos_site_")
    for path, text in (("game/crates/game-core/src/engine.rs", f'site: "{NAME}"'),
                       ("game/crates/host-sys/src/sites.rs", f"{short} => {CALLBACK};"),
                       ("game/crates/host-sys/src/ffi.rs", f"pub fn {CALLBACK}(c: *mut Ctx) -> c_int;"),
                       ("host/game_host.h", f"int {CALLBACK}(Ctx *c);"),
                       ("builder/crates/sites/tests/site_owners.txt", f"{NAME}\tcore"),
                       ("gpu/vk/switches.def", "SW(HOS_TOTK_FIXRES, kill, bool,")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    check_rows()
    src = (ROOT / "host/totk_dynres.c").read_text(encoding="utf-8")
    callbacks = src[src.index("enum { DYNRES_ONE"):]   # (from the first definition to the end: the file's own code)
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("CALLBACKS", callbacks))
    with tempfile.TemporaryDirectory(prefix="totk-dynres-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for case in ("on", "off", "oot"):
            subprocess.run([str(exe), case], check=True)
        subprocess.run([str(exe), "on", "integrated"], check=True)
    print("PASS: TotK's scene follows the Render resolution past 2560x1440, its dynamic resolution held at 100 %")


if __name__ == "__main__":
    main()
