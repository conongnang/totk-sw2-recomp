"""TotK's object pick target checked where the game loads it (sites totk.pickTarget*, host/totk_pick.c), with no game.

The game reads the address of the pick record of the object under the view's centre back from a render target frames
after drawing it, and the Purah Pad camera loads the record's first word as an actor. Issue #4 crashed there reading
guest 0x3c10: the record held 0x3c00 by then. This checks the three sites' rows (a replace of each load, in TotK's build
only), that the engine, the Rust bindings, the C header and the owners' list all name their callbacks, and the callbacks
compiled against a fake guest memory: issue #4's word, an unmapped record, an actor whose link record, component or its
object the game would fault on give 0; a live actor, a tagged or a null word go back as the game reads them; with
HOS_TOTK_PICK_GUARD=0 or in another game the load is the game's.

Run with python -I -B tests/test_totk_pick_guard.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

SITES = {   # name: (callback, fn, offset, the record's register, the word's register)
    "totk.pickTargetCamera": ("hos_site_totk_pick_camera", "f_821ffa9c", 0x378, 9, 20),
    "totk.pickTargetB": ("hos_site_totk_pick_b", "f_820af5dc", 0x40, 8, 0),
    "totk.pickTargetC": ("hos_site_totk_pick_c", "f_820bd4f8", 0x3c, 8, 20),
}

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static int totk = 1;
static const char *guard_env;
static char *fake_getenv(const char *name) { return !strcmp(name, "HOS_TOTK_PICK_GUARD") ? (char *)guard_env : NULL; }
#define getenv fake_getenv
#include "ENV_ON_H"
#undef getenv
static int hos_game_is_totk(void) { return totk; }
static int logged;
static void hos_log(const char *fmt, ...) { (void)fmt; logged++; }

/* the fake guest: host memory blocks, each with hos_mem_region's class (1 the image, 3 the heap) */
static _Alignas(16) uint8_t heap[0x4000], image[0x400];
static int hos_mem_region(uint64_t a, uint64_t n) {
    const uint64_t h = (uint64_t)(uintptr_t)heap, i = (uint64_t)(uintptr_t)image;
    if (a >= h && a + n <= h + sizeof heap) return 3;
    if (a >= i && a + n <= i + sizeof image) return 1;
    return 0;
}
static uint64_t at(uint64_t off) { return (uint64_t)(uintptr_t)heap + off; }
static void put64(uint64_t a, uint64_t v) { memcpy(GP(a), &v, 8); }
static void put32(uint64_t a, uint32_t v) { memcpy(GP(a), &v, 4); }

CALLBACKS

typedef int (*Site)(Ctx *);
static uint64_t run(Site fn, int rec, int out, uint64_t record) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[rec] = record;
    c.x[out] = 0xdeadull;
    assert(fn(&c) == 0);
    return c.x[out];
}

enum { RECORD = 0x10, ACTOR = 0x100, LINK = 0x800, COMP = 0xa00, OBJ = 0xc00 };
static void live_actor(void) {
    memset(heap, 0, sizeof heap);
    put64(at(RECORD), at(ACTOR));
    put64(at(ACTOR + 0x1a8), at(LINK));   /* (a link record on the heap, state 0: followed) */
    put64(at(ACTOR + 0x228), at(COMP));
    put64(at(COMP + 0x1c8), at(OBJ));
}

int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    Site sites[3] = {hos_site_totk_pick_camera, hos_site_totk_pick_b, hos_site_totk_pick_c};
    const int recs[3] = {9, 8, 8}, outs[3] = {20, 0, 20};
    if (!strcmp(mode, "off")) guard_env = "0";
    if (!strcmp(mode, "oot")) totk = 0;
    for (int s = 0; s < 3; s++) {
        Site fn = sites[s];
        const int r = recs[s], o = outs[s];
        live_actor();
        assert(run(fn, r, o, at(RECORD)) == at(ACTOR));   /* (a live actor: as the game reads it, any mode) */
        put64(at(RECORD), 0);
        assert(run(fn, r, o, at(RECORD)) == 0);           /* (an empty pick) */
        put64(at(RECORD), 0x123457ull);                    /* (tagged: a key, never followed) */
        assert(run(fn, r, o, at(RECORD)) == 0x123457ull);
        put64(at(RECORD), 0x3c00);                         /* (issue #4: the record's word a half float 1.0) */
        if (strcmp(mode, "on")) {   /* (the game's load: the word as it is, which the game would then fault on) */
            assert(run(fn, r, o, at(RECORD)) == 0x3c00);
            continue;
        }
        const int before = logged;
        assert(run(fn, r, o, at(RECORD)) == 0);
        assert(logged > before);                           /* (a dropped target is logged) */
        assert(run(fn, r, o, 0x3c00) == 0);                /* (the record itself not mapped) */
        live_actor();
        put64(at(ACTOR + 0x1a8), 0x5000);                  /* (the link record not mapped, state 0: followed) */
        assert(run(fn, r, o, at(RECORD)) == 0);
        put32(at(ACTOR + 0x24), 8);                        /* (state 7..11: the game does not follow it) */
        assert(run(fn, r, o, at(RECORD)) == at(ACTOR));
        live_actor();
        put64(at(ACTOR + 0x1a8), (uint64_t)(uintptr_t)image);   /* (in the image: the game's write would fault) */
        assert(run(fn, r, o, at(RECORD)) == 0);
        live_actor();
        put64(at(ACTOR + 0x228), 0x6000);                  /* (the component not mapped) */
        assert(run(fn, r, o, at(RECORD)) == 0);
        live_actor();
        put64(at(COMP + 0x1c8), 0x7000);                   /* (the component's object not mapped) */
        assert(run(fn, r, o, at(RECORD)) == 0);
        put64(at(COMP + 0x1c8), 0);                        /* (none: the game stops there) */
        assert(run(fn, r, o, at(RECORD)) == at(ACTOR));
        live_actor();
        put64(at(RECORD), at(sizeof heap - 0x100));        /* (the actor's fields run past mapped memory) */
        assert(run(fn, r, o, at(RECORD)) == 0);
    }
    return 0;
}
'''


def check_rows():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    for name, (callback, fn, offset, rec, _out) in SITES.items():
        rows = [s for s in table["site"] if s["name"] == name]
        assert len(rows) == 1, f"one {name} row"
        row = rows[0]
        assert row["at"] == "replace" and row["engine"] == callback and row["thread"] == "worker", row
        assert row["args"][0] == f"x{rec}:ptr:record", row   # (the camera's takes what its log line reads too)
        builds = row["builds"]
        assert list(builds) == ["6fc84352"], "TotK's build alone"
        assert builds["6fc84352"] == {"fn": fn, "offset": offset}, builds
        # The site is the signature's word of the load, `ldr x<out>, [x<rec>]`
        words = row["signature"].split()
        k = (offset - row["signature_offset"]) // 4
        assert 0 <= k < len(words), "the signature covers the load"
        out = SITES[name][4]
        assert int(words[k], 16) == 0xF9400000 | (rec << 5) | out, f"{name}: the site is ldr x{out}, [x{rec}]"
        short = callback.removeprefix("hos_site_")
        for path, text in (("game/crates/game-core/src/engine.rs", f'site: "{name}"'),
                           ("game/crates/host-sys/src/sites.rs", f"{short} => {callback};"),
                           ("game/crates/host-sys/src/ffi.rs", f"pub fn {callback}(c: *mut Ctx) -> c_int;"),
                           ("host/game_host.h", f"int {callback}(Ctx *c);"),
                           ("builder/crates/sites/tests/site_owners.txt", f"{name}\tcore")):
            assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"
    # The diagnostic of the read-back texel (HOS_TOTK_PICK_LOG=1): an event before the game packs it, TotK's build only
    rows = [s for s in table["site"] if s["name"] == "totk.pickReadback"]
    assert len(rows) == 1 and rows[0]["at"] == "before" and rows[0]["shape"] == "event", rows
    assert rows[0]["engine"] == "hos_site_totk_pick_readback" and list(rows[0]["builds"]) == ["6fc84352"], rows
    for path, text in (("game/crates/game-core/src/engine.rs", 'site: "totk.pickReadback"'),
                       ("game/crates/host-sys/src/sites.rs", "totk_pick_readback => hos_site_totk_pick_readback;"),
                       ("host/game_host.h", "int hos_site_totk_pick_readback(Ctx *c);"),
                       ("builder/crates/sites/tests/site_owners.txt", "totk.pickReadback	core")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    check_rows()
    src = (ROOT / "host/totk_pick.c").read_text(encoding="utf-8")
    callbacks = src[src.index("enum { PICK_ACTOR_SPAN"):]   # (from the first definition to the end: the file's own code)
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("CALLBACKS", callbacks))
    with tempfile.TemporaryDirectory(prefix="totk-pick-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for case in ("on", "off", "oot"):
            subprocess.run([str(exe), case], check=True)
    print("PASS: TotK's object pick target is checked where the game loads it")


if __name__ == "__main__":
    main()
