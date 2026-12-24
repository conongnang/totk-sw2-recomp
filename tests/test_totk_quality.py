"""TotK's quality sets (host/totk_quality.c, fix/shadowq), with no game: the sun shadow map size, the cascade range, the
grass range, the lightning above 60 fps and the steady detail, ported from TotK Recomp's sets shadow, cascade, grass,
lightning and steady.

The site rows: each in TotK's build alone, its form, rule, value and registers, its instruction at its offset the one the
callback or rule is written for (the controller's add w14, w14, #7; the loads of the cascade ends and the lightning
chances; the grass map's fmov and mov), each value a host symbol, each site in the owners' list and the shadow size's
callback named by the engine, the Rust bindings and the C header. Then the callbacks and helpers compiled with stubs: the
settings made valid (a size outside 512..4096 or not a multiple of 8 is the game's, the ranges clamped), the values the
rules read (0 at 100 %: the game's own), the grass textures' sides, the heaps' growth, the lightning scale (min(vsyncs,
1), 0 at or below 60 fps or with it off), the shadow size written in w14 with a fixed size and left alone without, the
grass's reach (each kind's distances further, none past the cells the game keeps loaded, off with HOS_TOTK_GRASS_REACH=0
or with one site missing), the steady detail's level 9 with its setting on and 0 by default, and nothing set in another game or where the sites are not
placed.

Run with python -I -B tests/test_totk_quality.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

# name: (fn, offset, at, rule or engine, value, args, the word at the offset)
SITES = {
    "totk.shadowSize": ("f_80948d88", 0x480, "before", "engine:hos_site_totk_shadow_size", None, ["w14:u32:size"],
                        0x11001DCE),   # add w14, w14, #7
    "totk.cascadeNear": ("f_80948d88", 0x564, "after", "scale_f32", "totk.cascadeScale", ["s16:f32:out"],
                         0xBC747AD0),   # ldr s16, [x22, x20, lsl #2]
    "totk.cascadeFar": ("f_80948d88", 0x5B8, "after", "scale_f32", "totk.cascadeScale", ["s7:f32:out"],
                        0xF941858D),   # ldr x13, [x12, #0x308] (then str s7, [x13, w16, sxtw #2])
    "totk.grassExtent": ("f_80ab9478", 0x60, "after", "scale_f32", "totk.grassScale", ["s0:f32:out"],
                         0x1E270100),   # fmov s0, w8 (62.5)
    "totk.grassStep": ("f_80ab9478", 0x70, "after", "scale_f32", "totk.grassScale", ["s1:f32:out"],
                       0x1E270101),   # fmov s1, w8 (3.90625)
    "totk.grassMap": ("f_80ab9478", 0x90, "after", "floor_u32", "totk.grassMapPx", ["w2:u32:out"],
                      0x52802002),   # mov w2, #0x100
    "totk.grassCut": ("f_80ab9478", 0xF0, "after", "floor_u32", "totk.grassCutPx", ["w2:u32:out"],
                      0x52801002),   # mov w2, #0x80
    "totk.grassHalfExtent": ("f_8211d960", 0x54, "after", "scale_f32", "totk.grassScale", ["s0:f32:out"],
                             0x1E270100),   # fmov s0, w8 (62.5)
    "totk.grassHalfHalf": ("f_8211d960", 0x5C, "after", "scale_f32", "totk.grassScale", ["s1:f32:out"],
                           0x1E270101),   # fmov s1, w8 (31.25)
    "totk.grassBlade": ("f_80ec3628", 0xA0, "after", "scale_f32", "totk.grassBlades", ["s1:f32:out"],
        0xBD404D41),   # ldr s1, [x10, #0x4c]
    "totk.grassBladeDraw": ("f_80ec3b20", 0x42C, "after", "scale_f32", "totk.grassBlades", ["s1:f32:out"],
        0xBD404D41),   # ldr s1, [x10, #0x4c]
    "totk.grassTurf": ("f_80dd1644", 0x4C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassTurfDraw": ("f_80ec7540", 0x310, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassTurfCross": ("f_81fb4a0c", 0x58, "after", "scale_f32", "totk.grassFar", ["s5:f32:out"],
        0xBD404D05),   # ldr s5, [x8, #0x4c]
    "totk.grassTurfCrossDraw": ("f_81fb4b78", 0x16C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D60),   # ldr s0, [x11, #0x4c]
    "totk.grassFlowerLong": ("f_81fb43f0", 0x2C, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassFlowerLongDraw": ("f_80ebc1a0", 0x11C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassFlower": ("f_81fb44c4", 0x2C, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassFlowerDraw": ("f_80ebe880", 0xEC, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassPetal": ("f_81fb4598", 0x2C, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassPetalDraw": ("f_80ec0f40", 0xEC, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassChips": ("f_81fb02d0", 0x28, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassChipsDraw": ("f_81fb033c", 0x158, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D60),   # ldr s0, [x11, #0x4c]
    "totk.grassLeaves": ("f_81fb0fa4", 0x28, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassLeavesDraw": ("f_81fb1010", 0x15C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D40),   # ldr s0, [x10, #0x4c]
    "totk.grassShells": ("f_81fb1a3c", 0x4C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassShellsDraw": ("f_81fb1e04", 0x15C, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D60),   # ldr s0, [x11, #0x4c]
    "totk.grassStones": ("f_81fb2804", 0x28, "after", "scale_f32", "totk.grassFar", ["s1:f32:out"],
        0xBD404D01),   # ldr s1, [x8, #0x4c]
    "totk.grassStonesDraw": ("f_81fb2870", 0x168, "after", "scale_f32", "totk.grassFar", ["s0:f32:out"],
        0xBD404D00),   # ldr s0, [x8, #0x4c]
    "totk.grassRingStart": ("f_80a6e3b0", 0x45C, "after", "scale_f32", "totk.grassFar", ["s2:f32:out"],
        0x1E221802),   # fdiv s2, s0, s2
    "totk.grassRingEnd": ("f_80a6e3b0", 0x468, "after", "scale_f32", "totk.grassFar", ["s2:f32:out"],
        0x1E221802),   # fdiv s2, s0, s2
    "totk.lightningFar": ("f_8070d674", 0x6BC, "after", "scale_f32", "totk.lightningScale", ["s2:f32:out"],
                          0xBD442902),   # ldr s2, [x8, #0x428] (0.013333)
    "totk.lightningNear": ("f_8070d674", 0x8F0, "after", "scale_f32", "totk.lightningScale", ["s9:f32:out"],
                           0xBD49BD09),   # ldr s9, [x8, #0x9bc] (0.01)
    "totk.lightningFlash": ("f_8070d674", 0xA44, "after", "scale_f32", "totk.lightningScale", ["s1:f32:out"],
                            0xBD49BD01),   # ldr s1, [x8, #0x9bc] (0.01)
    "totk.lodSteady": ("f_806dbc00", 0x90, "after", "floor_u32", "totk.lodSteady", ["w10:u32:out"],
                       0x39063409),   # strb w9, [x0, #0x18d] (then cmp w10, #8)
}
VALUES = {
    "totk.cascadeScale": "hos_totk_cascade_scale_bits",
    "totk.grassScale": "hos_totk_grass_scale_bits",
    "totk.grassMapPx": "hos_totk_grass_map_px",
    "totk.grassCutPx": "hos_totk_grass_cut_px",
    "totk.grassBlades": "hos_totk_grass_blades_bits",
    "totk.grassFar": "hos_totk_grass_far_bits",
    "totk.lightningScale": "hos_totk_lightning_scale_bits",
    "totk.lodSteady": "hos_totk_lod_steady",
}

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
static int totk = 1, placed = 1, logged;
static const char *lightning_env, *reach_env, *missing = "";
static char *fake_getenv(const char *name) {
    return !strcmp(name, "HOS_TOTK_LIGHTNING") ? (char *)lightning_env : !strcmp(name, "HOS_TOTK_GRASS_REACH") ? (char *)reach_env : NULL;
}
#define getenv fake_getenv
#include "ENV_ON_H"
#undef getenv
#include "QUALITY_H"
static int hos_game_is_totk(void) { return totk; }
static int game_site_placed(const char *name) { return placed && strcmp(name, missing); }
static void hos_log(const char *fmt, ...) { (void)fmt; logged++; }
/* (the settings at the start: the rows' values, their defaults unless a case sets them) */
static int setting_totk_shadow_resolution = 0, setting_totk_shadow_range = 100, setting_totk_grass_range = 100;
static int setting_totk_lod_steady = 0;
#define HOS_SETTING_START(field, otherwise) ((void)(otherwise), setting_##field)

CODE

static float f(uint32_t bits) { float v; memcpy(&v, &bits, 4); return v; }
static uint32_t b(float v) { uint32_t bits; memcpy(&bits, &v, 4); return bits; }

int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    if (!strcmp(mode, "pure")) {
        /* the settings made valid */
        TotkQuality q = hos_totk_quality_from(3, 150, 200, 1);
        assert(q.shadow == 2048 && q.shadow_range == 150 && q.grass_range == 200 && q.lightning == 1);
        /* the row's choices: 0 the game's, then 1024, 1536, 2048, 3072; anything else the game's */
        assert(hos_totk_quality_from(0, 100, 100, 1).shadow == 0);
        assert(hos_totk_quality_from(1, 100, 100, 1).shadow == 1024);
        assert(hos_totk_quality_from(2, 100, 100, 1).shadow == 1536);
        assert(hos_totk_quality_from(4, 100, 100, 1).shadow == 3072);
        assert(hos_totk_quality_from(5, 100, 100, 1).shadow == 0 && hos_totk_quality_from(-1, 100, 100, 1).shadow == 0);
        /* the ranges clamped */
        assert(hos_totk_quality_from(0, 10, 50, 0).shadow_range == 50);
        assert(hos_totk_quality_from(0, 900, 900, 0).shadow_range == 400);
        assert(hos_totk_quality_from(0, 100, 50, 0).grass_range == 100);   /* (less grass is not offered) */
        assert(hos_totk_quality_from(0, 100, 900, 0).grass_range == 200);   /* (nothing gained past it) */
        /* the rules' values: 0 at 100 %, the game's own */
        uint32_t cascade, grass, map, cut;
        q = hos_totk_quality_from(0, 100, 100, 1);
        hos_totk_quality_values(&q, &cascade, &grass, &map, &cut);
        assert(cascade == 0 && grass == 0 && map == 0 && cut == 0);
        q = hos_totk_quality_from(0, 200, 200, 1);
        hos_totk_quality_values(&q, &cascade, &grass, &map, &cut);
        assert(f(cascade) == 2.0f && f(grass) == 1.25f && map == 320 && cut == 160);   /* (the map follows the blades) */
        q = hos_totk_quality_from(0, 50, 150, 1);
        hos_totk_quality_values(&q, &cascade, &grass, &map, &cut);
        assert(f(cascade) == 0.5f && f(grass) == 1.25f && map == 320 && cut == 160);
        /* the reach: no kind of grass past the cells the game keeps loaded round the camera, 31.25 m each way for the
           blades (faded out at 25 m), the turf and the flowers (23.97 m at the most), 125 m for the crossed turf (40 m)
           and the nearer far ring (50.8 m); the game's own at 100 % */
        uint32_t blades, rest;
        hos_totk_grass_reach(100, &blades, &rest);
        assert(blades == 0 && rest == 0);
        for (int pct = 125; pct <= 200; pct += 25) {
            hos_totk_grass_reach(pct, &blades, &rest);
            assert(f(blades) < 1.0f && 25.0f / f(blades) <= 31.25f);
            assert(f(rest) == 100.0f / (float)pct && 50.8f / f(rest) <= 125.0f && 40.0f / f(rest) <= 125.0f);
        }
        for (int pct = 100; pct <= 400; pct += 25) {   /* (sides multiples of 32, never under the game's) */
            hos_totk_grass_sizes(pct, &map, &cut);
            assert(map % 32 == 0 && cut % 32 == 0 && map >= 256 && cut >= 128);
        }
        /* the heaps: the sun map's four layers of 2 bytes, three in flight, past the game's own 2048; the grass heap by area */
        assert(hos_totk_shadow_heap_kib(0) == 0 && hos_totk_shadow_heap_kib(1536) == 0 && hos_totk_shadow_heap_kib(2048) == 0);
        const uint32_t k3072 = hos_totk_shadow_heap_kib(3072), exact = (3072u * 3072 - 2048u * 2048) * 24 / 1024;
        assert(k3072 % 1024 == 0 && k3072 >= exact && k3072 < exact + 1024);   /* (123 MiB) */
        assert(hos_totk_grass_heap_kib(9318, 100) == 0);
        assert(hos_totk_grass_heap_kib(9318, hos_totk_grass_blades_pct(200)) == 6144);   /* (at 125 %: 9318 * 0.5625 = 5241 KiB, up to whole MiB) */
        assert(hos_totk_grass_heap_kib(9318, 200) % 1024 == 0);
        /* the lightning scale: min(vsyncs, 1); 0 (the game's chances) at 60 fps or slower, at the game's own step, or off */
        assert(f(hos_totk_lightning_bits(0.5f, 1)) == 0.5f);
        assert(f(hos_totk_lightning_bits(0.25f, 1)) == 0.25f);
        assert(hos_totk_lightning_bits(1.0f, 1) == 0 && hos_totk_lightning_bits(2.0f, 1) == 0);
        assert(hos_totk_lightning_bits(0.9998f, 1) == 0 && hos_totk_lightning_bits(0.97f, 1) == 0);   /* (60 fps' wobble) */
        assert(f(hos_totk_lightning_bits(0.9f, 1)) == 0.9f);   /* (67 fps) */
        assert(hos_totk_lightning_bits(0.0f, 1) == 0 && hos_totk_lightning_bits(0.5f, 0) == 0);
        return 0;
    }
    /* the settings read once */
    int *res = &setting_totk_shadow_resolution, *range = &setting_totk_shadow_range, *grass = &setting_totk_grass_range;
    if (!strcmp(mode, "set")) *res = 3, *range = 150, *grass = 200, setting_totk_lod_steady = 1;
    if (!strcmp(mode, "bad")) *res = 7, *range = 1000, *grass = 20;
    if (!strcmp(mode, "unplaced")) *res = 3, *range = 150, *grass = 200, placed = 0, setting_totk_lod_steady = 1;
    if (!strcmp(mode, "oot")) *res = 3, *range = 150, *grass = 200, totk = 0, setting_totk_lod_steady = 1;
    if (!strcmp(mode, "noreach")) *res = 3, *range = 150, *grass = 200, setting_totk_lod_steady = 1, reach_env = "0";
    if (!strcmp(mode, "onemissing")) *res = 3, *range = 150, *grass = 200, setting_totk_lod_steady = 1, missing = "totk.grassRingEnd";
    if (!strcmp(mode, "nolightning")) lightning_env = "0";
    const TotkQuality *q = hos_totk_quality();
    assert(q == hos_totk_quality());
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[14] = 1136;
    assert(hos_site_totk_shadow_size(&c) == 0);
    assert(logged > 0);   /* (the game's size said, and in TotK the settings) */
    hos_totk_lightning_step(0.5f);
    if (strcmp(mode, "set")) assert(hos_totk_grass_blades_bits == 0 && hos_totk_grass_far_bits == 0);
    const int no_reach = !strcmp(mode, "noreach") || !strcmp(mode, "onemissing");   /* (the map alone) */
    if (!strcmp(mode, "set") || no_reach) {
        if (!no_reach) assert(f(hos_totk_grass_blades_bits) == 0.8f && f(hos_totk_grass_far_bits) == 0.5f);
        assert(q->shadow == 2048 && c.x[14] == 2048);
        assert(f(hos_totk_cascade_scale_bits) == 1.5f && f(hos_totk_grass_scale_bits) == 1.25f);
        assert(hos_totk_grass_map_px == 320 && hos_totk_grass_cut_px == 160);
        assert(hos_totk_lightning_scale_bits == b(0.5f));
        assert(q->lod_steady == 1 && hos_totk_lod_steady == 9);   /* (past the setup's cmp w10, #8: its walk skipped) */
        hos_totk_lightning_step(1.0f);   /* (back at 60: the game's chances) */
        assert(hos_totk_lightning_scale_bits == 0);
        c.x[14] = 0xffffffff00000400ull;   /* (a W register: the fixed size zero-extended) */
        hos_site_totk_shadow_size(&c);
        assert(c.x[14] == 2048);
        return 0;
    }
    if (!strcmp(mode, "bad")) {   /* (no such choice: the game's size; the ranges clamped) */
        assert(q->shadow == 0 && c.x[14] == 1136);
        assert(f(hos_totk_cascade_scale_bits) == 4.0f && hos_totk_grass_scale_bits == 0 && hos_totk_grass_map_px == 0);
        return 0;
    }
    if (!strcmp(mode, "nolightning")) {
        assert(q->lightning == 0 && hos_totk_lightning_scale_bits == 0 && c.x[14] == 1136);
        return 0;
    }
    /* the defaults, the sites not placed, or another game: the game's own everywhere */
    assert(q->shadow == 0 && c.x[14] == 1136);
    assert(hos_totk_cascade_scale_bits == 0 && hos_totk_grass_scale_bits == 0);
    assert(hos_totk_grass_map_px == 0 && hos_totk_grass_cut_px == 0);
    assert(q->lod_steady == 0 && hos_totk_lod_steady == 0);   /* (off by default, unplaced or another game: the game's) */
    assert(hos_totk_lightning_scale_bits == (strcmp(mode, "oot") ? b(0.5f) : 0u));   /* (TotK's rule on by default) */
    return 0;
}
'''


def check_rows():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    for name, (fn, offset, at, how, value, args, word) in SITES.items():
        rows = [s for s in table["site"] if s["name"] == name]
        assert len(rows) == 1, f"one {name} row"
        row = rows[0]
        assert row["at"] == at and row["thread"] == "worker" and row["shape"] == "data" and row["args"] == args, row
        if how.startswith("engine:"):
            assert row["engine"] == how[7:] and "rule" not in row, row
        else:
            assert row["rule"] == how and row["value"] == value and "engine" not in row, row
        assert list(row["builds"]) == ["6fc84352"], f"{name}: TotK's build alone"
        assert row["builds"]["6fc84352"] == {"fn": fn, "offset": offset}, row["builds"]
        words = row["signature"].split()
        k = (offset - row["signature_offset"]) // 4
        assert 0 <= k < len(words), f"{name}: the signature covers the site's instruction"
        assert int(words[k].split("/")[0], 16) == word, f"{name}: the site's instruction is {word:08x}"
        assert f"{name}\tcore" in (ROOT / "builder/crates/sites/tests/site_owners.txt").read_text(encoding="utf-8"), name
    values = {v["name"]: v for v in table["value"]}
    for name, symbol in VALUES.items():
        assert values[name]["symbol"] == symbol and values[name]["type"] == "uint32_t", values.get(name)
        assert f"volatile uint32_t {symbol} = 0;" in (ROOT / "host/totk_quality.c").read_text(encoding="utf-8"), symbol
    for path, text in (("game/crates/game-core/src/engine.rs", 'site: "totk.shadowSize"'),
                       ("game/crates/host-sys/src/sites.rs", "totk_shadow_size => hos_site_totk_shadow_size;"),
                       ("game/crates/host-sys/src/ffi.rs", "pub fn hos_site_totk_shadow_size(c: *mut Ctx) -> c_int;"),
                       ("host/game_host.h", "int hos_site_totk_shadow_size(Ctx *c);")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    check_rows()
    src = (ROOT / "host/totk_quality.c").read_text(encoding="utf-8")
    code = src[src.index("/* (the values of the site table's quality rules"):]   # (the file's own code, after its includes)
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("QUALITY_H", (ROOT / "host/totk_quality.h").as_posix()).replace("CODE", code))
    with tempfile.TemporaryDirectory(prefix="totk-quality-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for mode in ("pure", "default", "set", "bad", "unplaced", "oot", "nolightning", "noreach", "onemissing"):
            r = subprocess.run([str(exe), mode], capture_output=True, text=True)
            if r.returncode:
                sys.exit(f"FAIL: {mode}: {r.stdout}{r.stderr}")
    print("PASS: TotK's shadow size, cascade range, grass range, lightning and steady detail rules")


if __name__ == "__main__":
    main()
