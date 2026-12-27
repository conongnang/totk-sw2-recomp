"""TotK's crash guards ported from TotK Recomp (sites totk.abilityTarget, totk.reportHandle, totk.hitListEmpty,
totk.brokenVariant; host/totk_guards.c), no game.

Crashes TotK Recomp guards on Switch 1 (its patch sets optref, ability, report and destruct) and that the Switch 2 build
has in the same code:
- An ability's target pick (Recall, Ultrahand) loads the result holder from its owner (+0x6b0) and the target actor
  from the holder; the holder can be all ones (players' reports) or reused memory, and the game faults on the holder,
  the actor, the actor's link record, its component or the reference word it updates.
- gsys::ModelScene::calcGPU_'s per-object loop follows a report handle and the row index it reads with no bound.
- A charged attack's hit pass hands an empty hit list's stale first item to the hit handler (above 60 fps the pool of
  10 hit records fills and the list stays empty): site totk.hitListEmpty jumps to the game's count check instead.
- A destructible actor with every piece broken has no model variant on, and its setup reads the first one's type at
  address 0 while the area loads: site totk.brokenVariant jumps to where the setup's own null tests go.

This checks both sites' rows (a replace of the load, TotK's build only, the signature's word the load itself), that the
engine, the Rust bindings, the C header and the owners' list name the callbacks, and the callbacks compiled against a
fake guest memory: an all-ones or unmapped holder and an actor, link record, component or reference word the game would
fault on give 0; a live actor, a tagged or null word go back as read; a handle below -1 or a row index of 0x8000 or more
gives -1 with the object's handle reset; a good handle and -1 go back as read; with HOS_TOTK_GUARDS=0 or in another
game the loads are the game's.

Run with python -I -B tests/test_totk_guards.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
import tomllib

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

SITES = {   # name: (callback, fn, offset, args, the load's word)
    "totk.abilityTarget": ("hos_site_totk_ability_target", "f_81c69a2c", 0x90, ["x8:ptr:holder"],
                           0xF9400115),   # ldr x21, [x8]
    "totk.reportHandle": ("hos_site_totk_report_handle", "f_8049a2dc", 0x34c,
                          ["x16:ptr:handles", "x15:u64:side", "x12:ptr:rows"],
                          0x78AF7A01),    # ldrsh x1, [x16, x15, lsl #1]
}

FIXTURE = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
#define GP(a) ((void *)(uintptr_t)(a))
static void hos_guest_copy(uint64_t a, const void *src, uint64_t n) { memcpy(GP(a), src, n); }   /* (host/hos.h's, with no mark) */
static int totk = 1;
static const char *guard_env;
static char *fake_getenv(const char *name) { return !strcmp(name, "HOS_TOTK_GUARDS") ? (char *)guard_env : NULL; }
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
static void put16(uint64_t a, uint16_t v) { memcpy(GP(a), &v, 2); }
static uint16_t get16(uint64_t a) { uint16_t v; memcpy(&v, GP(a), 2); return v; }

CALLBACKS

typedef int (*Site)(Ctx *);
static uint64_t target(uint64_t holder) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[8] = holder;
    c.x[21] = 0xdeadull;
    assert(hos_site_totk_ability_target(&c) == 0);
    return c.x[21];
}
static uint64_t handle(uint64_t handles, uint64_t side, uint64_t rows) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[16] = handles, c.x[15] = side, c.x[12] = rows;
    c.x[1] = 0xdeadull;
    assert(hos_site_totk_report_handle(&c) == 0);
    return c.x[1];
}

enum { HOLDER = 0x10, ACTOR = 0x100, LINK = 0x800, COMP = 0xa00, REF = 0xc00 };
enum { HANDLES = 0x2000, ROWS = 0x2100, STACK = 0x3000 };
static int hit(uint32_t count) {
    Ctx c;
    memset(&c, 0, sizeof c);
    c.x[31] = at(STACK);
    put32(at(STACK), count);
    put64(at(STACK + 8), at(STACK + 0x100));
    return hos_site_totk_hit_list_empty(&c);
}
static void live_actor(void) {
    memset(heap, 0, sizeof heap);
    put64(at(HOLDER), at(ACTOR));
    put64(at(ACTOR + 0x1a8), at(LINK));   /* (a link record on the heap, state 0: followed) */
    put64(at(ACTOR + 0x228), at(COMP));
    put64(at(COMP + 0xb0), at(REF));
}

int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    if (!strcmp(mode, "off")) guard_env = "0";
    if (!strcmp(mode, "oot")) totk = 0;
    const int on = !strcmp(mode, "on");

    /* ---- the ability's target */
    live_actor();
    assert(target(at(HOLDER)) == at(ACTOR));            /* (a live actor: as the game reads it, any mode) */
    put64(at(HOLDER), 0);
    assert(target(at(HOLDER)) == 0);                    /* (an empty pick) */
    put64(at(HOLDER), 0x123457ull);                     /* (tagged: the game skips it itself) */
    assert(target(at(HOLDER)) == 0x123457ull);
    if (on) {
        const int before = logged;
        assert(target(~0ull) == 0);                     /* (optref: the holder all ones, players' reports) */
        assert(logged > before);                        /* (a dropped target is logged) */
        assert(target(0xffff0000ffffffffull) == 0);     /* (MacNativeGames' value at a save load) */
        assert(target(0x5000) == 0);                    /* (the holder not mapped) */
        put64(at(HOLDER), 0x3c00);                      /* (the holder reused: its word no actor) */
        assert(target(at(HOLDER)) == 0);
        live_actor();
        put64(at(ACTOR + 0x1a8), 0x5000);               /* (the link record not mapped, state 0: followed) */
        assert(target(at(HOLDER)) == 0);
        put32(at(ACTOR + 0x24), 8);                     /* (state 7..11: the game does not follow it) */
        assert(target(at(HOLDER)) == at(ACTOR));
        live_actor();
        put64(at(ACTOR + 0x1a8), (uint64_t)(uintptr_t)image);   /* (in the image: the game's write would fault) */
        assert(target(at(HOLDER)) == 0);
        live_actor();
        put64(at(ACTOR + 0x228), 0x6000);               /* (the component not mapped) */
        assert(target(at(HOLDER)) == 0);
        put64(at(ACTOR + 0x228), 0);                    /* (none: the game stops there) */
        assert(target(at(HOLDER)) == at(ACTOR));
        live_actor();
        put64(at(COMP + 0xb0), 0x7000);                 /* (the reference not mapped: its +0x90 is written) */
        assert(target(at(HOLDER)) == 0);
        put64(at(COMP + 0xb0), (uint64_t)(uintptr_t)image);   /* (the reference word in the image) */
        assert(target(at(HOLDER)) == 0);
        put64(at(COMP + 0xb0), 0);                      /* (none: the game's cbz skips it) */
        assert(target(at(HOLDER)) == at(ACTOR));
        live_actor();
        put64(at(HOLDER), at(sizeof heap - 0x100));     /* (the actor's fields run past mapped memory) */
        assert(target(at(HOLDER)) == 0);
    } else {
        put64(at(HOLDER), 0x3c00);                      /* (the game's load: the word as it is) */
        assert(target(at(HOLDER)) == 0x3c00);
    }

    /* ---- the model scene's report handle: obj+0x98 + 2 * side, rows of 16 bytes, row 2h's first word n */
    memset(heap, 0, sizeof heap);
    put16(at(HANDLES + 2), 3);                          /* (side 1: handle 3) */
    put32(at(ROWS + 32 * 3), 5);                        /* (row 6: n = 5, a row pair as h is) */
    assert(handle(at(HANDLES), 1, at(ROWS)) == 3);
    put16(at(HANDLES + 2), 0xffff);                     /* (-1: no report, the game's own exit) */
    assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)-1);
    assert(get16(at(HANDLES + 2)) == 0xffff);
    put16(at(HANDLES + 2), 0x8001);                     /* (a negative handle other than -1) */
    if (on) {
        assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)-1);
        assert(get16(at(HANDLES + 2)) == 0xffff);       /* (reset as the game resets it after a use) */
        put16(at(HANDLES + 2), 3);
        put32(at(ROWS + 32 * 3), 0x3d4ccccd);           /* (WoE's crash: n the float 0.05) */
        assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)-1);
        assert(get16(at(HANDLES + 2)) == 0xffff);
        put16(at(HANDLES + 2), 3);
        put32(at(ROWS + 32 * 3), 0x8000);               /* (the first bad index) */
        assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)-1);
        put16(at(HANDLES + 2), 3);
        put32(at(ROWS + 32 * 3), 0x7fff);               /* (the last good one) */
        assert(handle(at(HANDLES), 1, at(ROWS)) == 3);
        put16(at(HANDLES + 2), 0x7fff);                 /* (row 2h past mapped memory) */
        assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)-1);
    } else {
        assert(handle(at(HANDLES), 1, at(ROWS)) == (uint64_t)(int64_t)(int16_t)0x8001);   /* (as the game reads it) */
        assert(get16(at(HANDLES + 2)) == 0x8001);
    }
    /* ---- the charged attack's hit list: count at [sp] */
    memset(heap, 0, sizeof heap);
    assert(hit(3) == 0);                                /* (hits: the game hands them on) */
    assert(hit(0) == on);                               /* (empty: to the game's count check, the guard on) */
    /* ---- the first enabled model variant of a destructible actor */
    Ctx v;
    memset(&v, 0, sizeof v);
    v.x[0] = at(0x40);
    assert(hos_site_totk_broken_variant(&v) == 0);      /* (a variant: its type read as shipped) */
    v.x[0] = 0;
    assert(hos_site_totk_broken_variant(&v) == on);     /* (none: past the read, the guard on) */
    return 0;
}
'''


JUMPS = {   # name: (callback, fn, offset, to, args, the word at the site, the word at to where the signature or a guard has it)
    "totk.hitListEmpty": ("hos_site_totk_hit_list_empty", "f_82a039c0", 0x3c4, 0x3d4, [], 0xF94002A8, 0xB98003E8),
    # (ldr x8, [x21], the stale item's read; ldrsw x8, [sp])
    "totk.brokenVariant": ("hos_site_totk_broken_variant", "f_809a6bbc", 0x94, 0xd4, ["x0:ptr:variant"], 0xB9400008, None),
    # (ldr w8, [x0], the missing variant's type)
}


def check_bindings(name, callback):
    short = callback.removeprefix("hos_site_")
    for path, text in (("game/crates/game-core/src/engine.rs", f'site: "{name}"'),
                       ("game/crates/host-sys/src/sites.rs", f"{short} => {callback};"),
                       ("game/crates/host-sys/src/ffi.rs", f"pub fn {callback}(c: *mut Ctx) -> c_int;"),
                       ("host/game_host.h", f"int {callback}(Ctx *c);"),
                       ("builder/crates/sites/tests/site_owners.txt", f"{name}\tcore")):
        assert text in (ROOT / path).read_text(encoding="utf-8"), f"{path} names the site: {text}"


def check_rows():
    table = tomllib.loads((ROOT / "game/sites/sites.toml").read_text(encoding="utf-8"))
    for name, (callback, fn, offset, args, word) in SITES.items():
        rows = [s for s in table["site"] if s["name"] == name]
        assert len(rows) == 1, f"one {name} row"
        row = rows[0]
        assert row["at"] == "replace" and row["engine"] == callback and row["thread"] == "worker", row
        assert row["shape"] == "data" and row["args"] == args, row
        builds = row["builds"]
        assert list(builds) == ["6fc84352"], "TotK's build alone"
        assert builds["6fc84352"] == {"fn": fn, "offset": offset}, builds
        words = row["signature"].split()
        k = (offset - row["signature_offset"]) // 4
        assert 0 <= k < len(words), "the signature covers the load"
        assert int(words[k].split("/")[0], 16) == word, f"{name}: the site is the load {word:#x}"
        check_bindings(name, callback)
    for name, (callback, fn, offset, to, args, word, landing) in JUMPS.items():
        rows = [s for s in table["site"] if s["name"] == name]
        assert len(rows) == 1, f"one {name} row"
        row = rows[0]
        assert row["at"] == "jump" and row["engine"] == callback and row["thread"] == "worker", row
        assert list(row["builds"]) == ["6fc84352"], "TotK's build alone"
        assert row["builds"]["6fc84352"] == {"fn": fn, "offset": offset, "to": to}, row["builds"]
        assert row["args"] == args, row
        words = row["signature"].split()
        k = (offset - row["signature_offset"]) // 4
        assert int(words[k], 16) == word, f"{name}: the site is the read {word:#x}"
        if landing:
            assert int(words[(to - row["signature_offset"]) // 4], 16) == landing, f"{name}: to is {landing:#x}"
        check_bindings(name, callback)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    check_rows()
    src = (ROOT / "host/totk_guards.c").read_text(encoding="utf-8")
    callbacks = src[src.index("enum { GUARD_ACTOR_SPAN"):]   # (from the first definition to the end: the file's own code)
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("CALLBACKS", callbacks))
    with tempfile.TemporaryDirectory(prefix="totk-guards-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for case in ("on", "off", "oot"):
            subprocess.run([str(exe), case], check=True)
    print("PASS: TotK's ability target, report handle, empty hit list and missing model variant are checked where the game reads them")


if __name__ == "__main__":
    main()
