"""TotK's dynamic texture heap grown with the picture (host/totk_heap.c), with no game.

The Switch 2 Edition sizes DynamicTextureAllocatorMem (carved from Graphics) for its own 2560x1440 picture; above it the
inventory crashed at 4K. This checks the growth (TotK Recomp's formula over the Switch 2's picture and scene: none at or
under 2560x1440 with its 1920x1080 scene, whole MiB above, the scene adding its own share) and the rewrite of a HeapDef
built here (a BYML: Heaps -> <name> -> Size): both sizes grow by the same amount in place, the file's size unchanged,
another heap untouched, and a table without those heaps or not a BYML left alone.

Issue 22: the "RSDB" heap, which the game's own rows nearly fill, grows at every picture, so that a mod's added actors fit:
the served HeapDef has it 4096 KiB larger (HOS_TOTK_RSDB_HEAP another number, 0 the game's own file), made from a mod's own
HeapDef where one has it, in TotK alone.

Run with python -I -B tests/test_totk_heap.py [--cc clang].
"""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]
MATHS = [] if os.name == "nt" else ["-lm"]
# (Linux: windows.h and what a cut calls of it are the host's own, host/posix. The warnings left out are gcc's alone, of
# win32_posix.c, which the game builds with clang)
POSIX = [] if os.name == "nt" else ["-I" + str(ROOT / "host/posix"), str(ROOT / "host/posix/win32_posix.c"),
                                    "-Wno-format-truncation", "-Wno-clobbered", "-lpthread", "-ldl", *MATHS]


def byml(heaps):
    """A version 7 BYML: {"Heaps": {name: {"Size": int}}}, little-endian, the key table sorted"""
    keys = sorted({"Heaps", "Size", *heaps})
    kid = {k: i for i, k in enumerate(keys)}
    out = bytearray(16)
    # key table
    ktab = len(out)
    strs = b"".join(k.encode() + b"\0" for k in keys)
    head = 4 + 4 * len(keys)
    out += struct.pack("<I", 0xC2 | len(keys) << 8)
    at = head
    for k in keys:
        out += struct.pack("<I", at)
        at += len(k.encode()) + 1
    out += strs
    while len(out) % 4:
        out += b"\0"

    def dict_node(items):   # items: (key, type, value) sorted by key id
        node = len(out)
        out.extend(struct.pack("<I", 0xC1 | len(items) << 8))
        for k, t, v in sorted(items, key=lambda x: kid[x[0]]):
            out.extend(struct.pack("<II", kid[k] | t << 24, v))
        return node

    sizes = {name: dict_node([("Size", 0xD1, size)]) for name, size in heaps.items()}
    heaps_node = dict_node([(name, 0xC1, sizes[name]) for name in heaps])
    root = dict_node([("Heaps", 0xC1, heaps_node)])
    struct.pack_into("<2sHIII", out, 0, b"YB", 7, ktab, 0, root)
    return bytes(out)


FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
GRASS
GROWTH
static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); assert(f);
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(*n); assert(fread(d, 1, *n, f) == *n); fclose(f); return d;
}
int main(int argc, char **argv) {
    (void)argc;
    /* the growth: none at the game's own sizes or under, whole MiB above */
    assert(hos_totk_heap_growth_kib(212992, 2560, 1440, 1920, 1080) == 0);
    assert(hos_totk_heap_growth_kib(212992, 1920, 1080, 1288, 720) == 0);
    const uint32_t g4k = hos_totk_heap_growth_kib(212992, 3840, 2160, 2880, 1620);
    assert(g4k % 1024 == 0 && (212992 + g4k) % 1024 == 0);
    assert(g4k == 745472 - 212992);   /* (run heap-auto's line) */
    assert(hos_totk_heap_growth_kib(212992, 3840, 2160, 3840, 2160) == 1118208 - 212992);   /* (run heap-100's) */
    /* the rewrite */
    size_t n;
    uint8_t *d = load(argv[1], &n);
    const size_t n0 = n;
    int32_t was[2], now[2], grass[2];
    assert(hos_totk_heapdef_grow(d, n, 3840, 2160, 2880, 1620, 0, 100, was, now, grass) == 1);
    assert(grass[0] == 0 && grass[1] == 0);   /* (the grass heap not asked for) */
    assert(was[0] == 212992 && was[1] == 403456 && now[0] == 745472 && now[1] == 403456 + (745472 - 212992));
    assert(n == n0);
    uint8_t *again = load(argv[1], &n);   /* (only the two Size words changed: another heap kept) */
    int diff = 0;
    for (size_t i = 0; i < n; i++) diff += d[i] != again[i];
    assert(diff >= 2 && diff <= 8);
    memcpy(d, again, n);
    assert(hos_totk_heapdef_grow(d, n, 2560, 1440, 1920, 1080, 0, 100, was, now, grass) == 0);   /* (no growth: untouched) */
    assert(!memcmp(d, again, n));
    /* (fix/shadowq: a larger sun shadow map adds its KiB to both at the game's own picture; a grass range grows 草 alone) */
    assert(hos_totk_heapdef_grow(d, n, 2560, 1440, 1920, 1080, 75776, 100, was, now, grass) == 1);
    assert(now[0] == 212992 + 75776 && now[1] == 403456 + 75776 && grass[1] == 0);
    memcpy(d, again, n);
    assert(hos_totk_heapdef_grow(d, n, 2560, 1440, 1920, 1080, 0, 200, was, now, grass) == 1);
    assert(now[0] == 212992 && now[1] == 403456 && grass[0] == 9318 && grass[1] == 9318 + 28672);
    {   /* (only the grass heap's Size word changed) */
        int changed = 0;
        for (size_t i = 0; i < n; i++) changed += d[i] != again[i];
        assert(changed >= 1 && changed <= 4);
    }
    memcpy(d, again, n);
    assert(hos_totk_heapdef_grow(d, n, 3840, 2160, 2880, 1620, 1024, 150, was, now, grass) == 1);   /* (all three) */
    assert(now[0] == 745472 + 1024 && grass[1] > grass[0]);
    uint8_t *none = load(argv[2], &n);
    assert(hos_totk_heapdef_grow(none, n, 3840, 2160, 2880, 1620, 0, 200, was, now, grass) == 0);   /* (no such heaps) */
    memcpy(none, "XX", 2);
    assert(hos_totk_heapdef_grow(none, n, 3840, 2160, 2880, 1620, 0, 200, was, now, grass) == 0);   /* (not a BYML) */
    /* (issue 22: the RSDB heap alone, by what is asked; nothing without it) */
    int32_t a = 0, b = 0;
    d = load(argv[1], &n);
    assert(hos_totk_heapdef_grow_rsdb(d, n, 0, &a, &b) == 0 && !memcmp(d, again, n));
    assert(hos_totk_heapdef_grow_rsdb(d, n, 4096, &a, &b) == 1 && a == 9728 && b == 9728 + 4096);
    {
        int changed = 0;
        for (size_t i = 0; i < n; i++) changed += d[i] != again[i];
        assert(changed >= 1 && changed <= 4);
    }
    assert(hos_totk_heapdef_grow_rsdb(d, n, 1024, &a, &b) == 1 && a == 9728 + 4096);
    for (size_t k = 0; k < n; k++) {   /* (cut anywhere: refused, or whole, and never written past its end) */
        uint8_t *cut = malloc(k + 1);
        memcpy(cut, again, k), cut[k] = 0xa5;
        hos_totk_heapdef_grow_rsdb(cut, k, 4096, &a, &b);
        assert(cut[k] == 0xa5);
        free(cut);
    }
    d = load(argv[2], &n), none = load(argv[2], &n);
    assert(hos_totk_heapdef_grow_rsdb(d, n, 4096, &a, &b) == 0 && !memcmp(d, none, n));
    puts("ok");
    return 0;
}
'''

# the whole of host/totk_heap.c from its reader on, asked for the HeapDef as host/nn_fs.c asks it: one start a mode
SERVED = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define hos_game_path_a fake_game_path
#define env_on_or(name, otherwise) (getenv(name) ? atoi(getenv(name)) != 0 : (otherwise))
typedef struct { int shadow, grass_range; } TotkQuality;
static const char *dir;
static int totk = 1, mod_has, written;
static uint8_t *served;
static size_t served_n;
static int hos_game_is_totk(void) { return totk; }
static DWORD fake_game_path(char *out, DWORD cap) { return (DWORD)snprintf(out, cap, "%s\\game.exe", dir); }
static void hos_log(const char *fmt, ...) { (void)fmt; }
static void hos_totk_picture_size(uint32_t *w, uint32_t *h) { *w = 2560, *h = 1440; }
static void hos_totk_scene_now(uint32_t *w, uint32_t *h) { *w = 1920, *h = 1080; }
static const TotkQuality *hos_totk_quality(void) { static const TotkQuality q = {0, 100}; return &q; }
static uint32_t hos_totk_shadow_heap_kib(int s) { (void)s; return 0; }
static int hos_totk_grass_blades_pct(int p) { return p; }
static int hos_totk_distance_choice(void) { return 0; }
static uint32_t hos_totk_distance_heap_kib(int c) { (void)c; return 0; }
static uint8_t *load(const char *name, size_t *n) {
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb"); assert(f);
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(*n); assert(fread(d, 1, *n, f) == *n); fclose(f); return d;
}
uint8_t *hos_zs_read_romfs(const char *rel, size_t *n, size_t limit) { (void)rel, (void)limit; return load("heapdef.byml", n); }
uint8_t *hos_zs_read(const char *path, size_t *n, size_t limit) { (void)limit; return load(path, n); }
int hos_mods_file(const char *rel, char *out, size_t cap) { (void)rel; return mod_has && snprintf(out, cap, "mod.byml") < (int)cap; }
int hos_zs_write(const char *path, const uint8_t *data, size_t n) {
    (void)path; written++; served = malloc(n); memcpy(served, data, n); served_n = n; return 1;
}
GRASS
FILE_C
int main(int argc, char **argv) {
    assert(argc == 4);
    const char *mode = argv[1], *rel = "System/HeapSize/Product.Nin_Ounce_NVN2.HeapDef.byml.zs";
    const int want = atoi(argv[3]);   /* (the RSDB heap's size served; 0: the game's or the mod's file as it is) */
    char out[MAX_PATH];
    dir = argv[2];
    mod_has = !strcmp(mode, "mod"), totk = strcmp(mode, "oot") != 0;
    assert(hos_totk_heapdef_redirect("RSDB/ActorInfo.Product.143.rstbl.byml.zs", out, sizeof out) == 0);
    assert(hos_totk_heapdef_redirect(rel, out, sizeof out) == (want != 0) && written == (want != 0));
    assert(hos_totk_heapdef_redirect(rel, out, sizeof out) == (want != 0) && written == (want != 0));   /* (made once) */
    if (!want) return 0;
    Byml b = {served, served_n, 0};
    uint32_t root = 0, heaps = 0;
    int32_t size;
    assert(strstr(out, "cache/totk-heap/2560x1440-1920x1080/Product.Nin_Ounce_NVN2.HeapDef.byml.zs"));
    assert(u32_at(&b, 4, &b.keys) && u32_at(&b, 12, &root) && u32_at(&b, field(&b, root, "Heaps", 0xc1), &heaps));
    memcpy(&size, served + heap_size_field(&b, heaps, "RSDB"), 4);
    assert(size == want);
    memcpy(&size, served + heap_size_field(&b, heaps, "Graphics"), 4);   /* (the picture asked for nothing) */
    assert(size == 403456);
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_heap.c").read_text(encoding="utf-8")
    start = src.index("enum { GAME_PW")
    end = src.index("/* What the RSDB heap gets more, in KiB")
    growth = src[start:end]
    quality = (ROOT / "host/totk_quality.c").read_text(encoding="utf-8")
    grass = block(quality, "uint32_t hos_totk_grass_heap_kib(uint32_t kib, int pct) {")
    fixture = FIXTURE.replace("GRASS", grass).replace("GROWTH", growth)
    whole = SERVED.replace("GRASS", grass).replace("FILE_C", src[start:])
    with tempfile.TemporaryDirectory(prefix="totk-heap-") as tmp:
        t = Path(tmp)
        heaps = {"DynamicTextureAllocatorMem": 212992, "Graphics": 403456, "RSDB": 9728, "Sound": 4096, "草": 9318}
        (t / "heapdef.byml").write_bytes(byml(heaps))
        (t / "mod.byml").write_bytes(byml({**heaps, "RSDB": 20000}))
        (t / "other.byml").write_bytes(byml({"Sound": 4096}))
        (t / "fixture.c").write_text(fixture, encoding="utf-8")
        exe = t / "fixture.exe"
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", str(t / "fixture.c"), "-o", str(exe),
                        *MATHS], check=True)
        subprocess.run([str(exe), str(t / "heapdef.byml"), str(t / "other.byml")], check=True)
        (t / "served.c").write_text(whole, encoding="utf-8")
        exe = t / "served.exe"
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unknown-warning-option",
                        "-Wno-format-truncation", str(t / "served.c"), "-o", str(exe), *POSIX], check=True)
        clean = {k: v for k, v in os.environ.items() if not k.upper().startswith("HOS_TOTK_")}
        for mode, env, want in (("game", {}, 9728 + 4096), ("game", {"HOS_TOTK_RSDB_HEAP": "8192"}, 9728 + 8192),
                                ("game", {"HOS_TOTK_RSDB_HEAP": "0"}, 0), ("game", {"HOS_TOTK_HEAP": "0"}, 0),
                                ("mod", {}, 20000 + 4096), ("oot", {}, 0)):
            r = subprocess.run([str(exe), mode, str(t), str(want)], env={**clean, **env}, capture_output=True, text=True)
            if r.returncode:
                sys.exit(f"FAIL: the served HeapDef: {mode} {env}: {r.stdout}{r.stderr}")
    print("PASS: TotK's dynamic texture heap grows with a picture over 2560x1440, its RSDB heap for mods' rows")


if __name__ == "__main__":
    main()
