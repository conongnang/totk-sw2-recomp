"""TotK's draw distance (host/totk_distance.c, fix/view), with no game.

An actor table built here (a BYML of version 7: an array of records with Category, DisplayRadius and LoadRadius): at a
setting the scenery's DisplayRadius grows by it up to 1000 m, its LoadRadius stays at least 20 m past that and is never
less than the game's; a creature, a radius past 1000 m and a record without radii are left alone, the file's size and
every other byte unchanged. A table cut short or no table at all is refused with nothing written. Then the actor heaps of
a HeapDef: both grown by the setting's memory, or neither where one is missing. And the radii are lengthened only when
the game was given the grown heaps, and in TotK alone. A mod's own actor table is the one lengthened (issue 22): the game's
took its place, without the actors the mod adds.

Run with python -I -B tests/test_totk_distance.py [--cc clang].
"""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_totk_heap import POSIX, byml  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

ROWS = [   # (Category, DisplayRadius, LoadRadius)
    ("MapStatic", 100.0, 200.0),       # drawn further, the game's load radius already enough
    ("MapStatic", 600.0, 700.0),       # both further
    ("Cave", 900.0, 1000.0),           # held to 1000 and 1020
    ("MapMerged", 2500.0, 2600.0),     # past 1000 m: left
    ("Enemy", 150.0, 250.0),           # no scenery
    ("ObjectGeneral", None, None),     # no radii
]


def actor_table():
    keys, cats = ["Category", "DisplayRadius", "LoadRadius"], sorted({r[0] for r in ROWS})
    out = bytearray(16)

    def table(names):
        at, off = len(out), 4 + 4 * (len(names) + 1)
        out.extend(struct.pack("<I", 0xC2 | len(names) << 8))
        for s in [*names, ""]:
            out.extend(struct.pack("<I", off))
            off += len(s) + 1
        out.extend(b"".join(s.encode() + b"\0" for s in names))
        out.extend(b"\0" * (-len(out) % 4))
        return at

    ktab, stab = table(keys), table(cats)
    nodes = []
    for cat, display, load in ROWS:
        nodes.append(len(out))
        items = [(0, 0xA0, struct.pack("<I", cats.index(cat)))]
        if display:
            items += [(1, 0xD2, struct.pack("<f", display)), (2, 0xD2, struct.pack("<f", load))]
        out.extend(struct.pack("<I", 0xC1 | len(items) << 8))
        for k, t, v in items:
            out.extend(struct.pack("<I", k | t << 24) + v)
    root = len(out)
    types = b"\xc1" * len(nodes)
    out.extend(struct.pack("<I", 0xC0 | len(nodes) << 8) + types + b"\0" * (-len(types) % 4))
    out.extend(b"".join(struct.pack("<I", n) for n in nodes))
    struct.pack_into("<2sHIII", out, 0, b"YB", 7, ktab, stab, root)
    return bytes(out), [n + 4 + 8 + 4 for n in nodes]


FIXTURE = r'''
#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "DISTANCE_H"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define hos_game_path_a fake_game_path
static int totk = 1, grown = 1, mod_has, setting_totk_draw_distance, written;
static const char *table_path;
static uint8_t *served;
static size_t served_n;
static int hos_game_is_totk(void) { return totk; }
static DWORD fake_game_path(char *out, DWORD cap) { return (DWORD)snprintf(out, cap, "%s\\game.exe", table_path); }
static void hos_log(const char *fmt, ...) { (void)fmt; }
#define HOS_SETTING_START(field, otherwise) ((void)(otherwise), setting_##field)
static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); assert(f);
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(*n); assert(fread(d, 1, *n, f) == *n); fclose(f); return d;
}
uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit) {
    (void)rel, (void)limit;
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s/actors.byml", table_path);
    return load(p, n);
}
uint8_t *hos_zs_read(const char *path, size_t *n, size_t limit) { (void)limit; return load(path, n); }
int hos_mods_file(const char *rel, char *out, size_t cap) {
    (void)rel;
    return mod_has && snprintf(out, cap, "%s/mod.byml", table_path) < (int)cap;
}
int hos_zs_write(const char *path, const uint8_t *data, size_t n) {
    (void)path; written++; served = malloc(n); memcpy(served, data, n); served_n = n; return 1;
}
HEAP
int hos_totk_heap_actors_grown(void) { return grown; }
DISTANCE
static float at(const uint8_t *p, int off) { float f; memcpy(&f, p + off, 4); return f; }
int main(int argc, char **argv) {
    (void)argc;
    const char *mode = argv[1];
    table_path = argv[2];
    static const int rec[] = {OFFSETS};
    char out[MAX_PATH], p[MAX_PATH];
    const char *rel = "RSDB/ActorInfo.Product.143.rstbl.byml.zs";
    if (!strcmp(mode, "pure")) {
        size_t n;
        snprintf(p, sizeof p, "%s/actors.byml", table_path);
        uint8_t *was = load(p, &n), *d = load(p, &n);
        assert(hos_totk_distance_apply(d, n, 150) == 3);
        assert(at(d, rec[0]) == 150.0f && at(d, rec[0] + 8) == 200.0f);
        assert(at(d, rec[1]) == 900.0f && at(d, rec[1] + 8) == 920.0f);
        assert(at(d, rec[2]) == 1000.0f && at(d, rec[2] + 8) == 1020.0f);
        int diff = 0;   /* (every other byte the game's) */
        for (size_t i = 0; i < n; i++) {
            int ours = 0;
            for (int r = 0; r < 3; r++) ours |= (i >= (size_t)rec[r] && i < (size_t)rec[r] + 4) || (i >= (size_t)rec[r] + 8 && i < (size_t)rec[r] + 12);
            diff += !ours && d[i] != was[i];
        }
        assert(diff == 0);
        /* cut anywhere, or no table: refused, or read whole, but never half written */
        for (size_t k = 0; k < n; k++) {
            uint8_t *cut = malloc(k + 1);
            memcpy(cut, was, k);
            if (hos_totk_distance_apply(cut, k, 150) < 0) assert(!memcmp(cut, was, k));
            free(cut);
        }
        /* nearer: the drawn radius alone, the loaded one and every other byte the game's; a radius past the limit stays */
        memcpy(d, was, n);
        assert(hos_totk_distance_apply(d, n, 50) == 3);
        for (int r = 0; r < 3; r++) assert(at(d, rec[r]) == at(was, rec[r]) * 0.5f && at(d, rec[r] + 8) == at(was, rec[r] + 8));
        for (int r = 0; r < 3; r++) memcpy(d + rec[r], was + rec[r], 4);
        assert(!memcmp(d, was, n));
        memcpy(d, was, n);
        assert(hos_totk_distance_apply(d, n, 100) == 0 && !memcmp(d, was, n));
        memcpy(d, was, n), d[2] = 6;
        assert(hos_totk_distance_apply(d, n, 150) == -1);
        /* the choices: another number is the game's; the more the radii grow, the more memory */
        assert(hos_totk_distance_pct(0) == 100 && hos_totk_distance_heap_kib(0) == 0);
        assert(hos_totk_distance_pct(9) == 100 && hos_totk_distance_pct(-1) == 100 && hos_totk_distance_heap_kib(9) == 0);
        assert(hos_totk_distance_pct(1) == 120 && hos_totk_distance_pct(2) == 135 && hos_totk_distance_pct(3) == 150);
        assert(hos_totk_distance_pct(4) == 70 && hos_totk_distance_pct(5) == 50);
        assert(hos_totk_distance_heap_kib(4) == 0 && hos_totk_distance_heap_kib(5) == 0);
        assert(hos_totk_distance_heap_kib(1) > 14 * 1024 && hos_totk_distance_heap_kib(2) > 35 * 1024 && hos_totk_distance_heap_kib(3) > 44 * 1024);
        /* the heaps: both or neither */
        int32_t a = 0, b = 0;
        snprintf(p, sizeof p, "%s/heapdef.byml", table_path);
        d = load(p, &n), was = load(p, &n);
        assert(hos_totk_heapdef_grow_actors(d, n, 0, &a, &b) == 0 && !memcmp(d, was, n));
        assert(hos_totk_heapdef_grow_actors(d, n, 32768, &a, &b) == 1 && a == 487424 && b == 487424 + 32768);
        assert(hos_totk_heapdef_grow_actors(d, n, 1024, &a, &b) == 1 && a == 487424 + 32768);
        snprintf(p, sizeof p, "%s/noactor.byml", table_path);
        d = load(p, &n), was = load(p, &n);
        assert(hos_totk_heapdef_grow_actors(d, n, 32768, &a, &b) == 0 && !memcmp(d, was, n));
        return 0;
    }
    const int nearer = !strcmp(mode, "nearer");   /* (needs no heap: made with the heaps not grown too) */
    setting_totk_draw_distance = nearer ? 5 : strcmp(mode, "default") ? 2 : 0;
    if (!strcmp(mode, "nogrow") || nearer) grown = 0;
    if (!strcmp(mode, "oot")) totk = 0;
    mod_has = !strcmp(mode, "mod");
    const int on = !strcmp(mode, "set") || mod_has || nearer;
    assert(hos_totk_distance_redirect("RSDB/GameActorInfo.Product.143.rstbl.byml.zs", out, sizeof out) == 0);
    assert(hos_totk_distance_redirect("RSDB/ActorInfo.Product.", out, sizeof out) == 0);
    assert(hos_totk_distance_redirect(rel, out, sizeof out) == on && written == on);
    assert(hos_totk_distance_redirect(rel, out, sizeof out) == on && written == on);   /* (made once) */
    if (on) assert(strstr(out, "cache/totk-distance/ActorInfo.Product.143.rstbl.byml.zs") && at(served, rec[0]) == (nearer ? 50.0f : 135.0f) && served_n > 0);
    size_t own, theirs;
    if (mod_has) assert(load(strcat(strcpy(p, table_path), "/mod.byml"), &theirs) &&
                        load(strcat(strcpy(p, table_path), "/actors.byml"), &own) && theirs > own && served_n == theirs);
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    distance = (ROOT / "host/totk_distance.c").read_text(encoding="utf-8")
    distance = distance[distance.index("#define DISPLAY_MOST"):]
    heap = (ROOT / "host/totk_heap.c").read_text(encoding="utf-8")
    reader = heap[heap.index("typedef struct { uint8_t *p; size_t n; uint32_t keys; } Byml;"):
                  heap.index("/* The growth in KiB of a heap of `kib`")]
    grow = heap[heap.index("int hos_totk_heapdef_grow_actors("):heap.index("/* The game folder, with its separator */")]
    reader = reader.replace("static int u32_at(", "static int byml_u32_at(").replace("u32_at(b,", "byml_u32_at(b,")
    grow = grow.replace("u32_at(&b,", "byml_u32_at(&b,")
    table, offsets = actor_table()
    fixture = (FIXTURE.replace("DISTANCE_H", (ROOT / "host/totk_distance.h").as_posix()).replace("HEAP\n", reader + grow + "\n")
               .replace("OFFSETS", ", ".join(map(str, offsets))).replace("DISTANCE\n", distance + "\n"))
    layout = (ROOT / "host/totk_layout.c").read_text(encoding="utf-8")
    assert layout.index("if (hos_totk_heapdef_redirect(rel") < layout.index("if (hos_totk_distance_redirect(rel")
    with tempfile.TemporaryDirectory(prefix="totk-distance-") as tmp:
        t = Path(tmp)
        (t / "actors.byml").write_bytes(table)
        (t / "mod.byml").write_bytes(table + b"the rows a mod adds")
        (t / "heapdef.byml").write_bytes(byml({"ActorInstanceHeap": 487424, "Actor": 573440, "Sound": 4096}))
        (t / "noactor.byml").write_bytes(byml({"ActorInstanceHeap": 487424, "Sound": 4096}))
        (t / "fixture.c").write_text(fixture, encoding="utf-8")
        exe = t / "fixture.exe"
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        "-Wno-unknown-warning-option", "-Wno-format-truncation",
                        str(t / "fixture.c"), "-o", str(exe), *POSIX], check=True)
        for mode in ("pure", "default", "set", "nearer", "mod", "nogrow", "oot"):
            r = subprocess.run([str(exe), mode, str(t)], capture_output=True, text=True)
            if r.returncode:
                sys.exit(f"FAIL: {mode}: {r.stdout}{r.stderr}")
    print("PASS: TotK's scenery drawn further from its actor table, with the actor heaps grown for it")


if __name__ == "__main__":
    main()
