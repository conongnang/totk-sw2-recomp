"""TotK's dynamic texture heap grown with the picture (host/totk_heap.c), with no game.

The Switch 2 Edition sizes DynamicTextureAllocatorMem (carved from Graphics) for its own 2560x1440 picture; above it the
inventory crashed at 4K. This checks the growth (TotK Recomp's formula over the Switch 2's picture and scene: none at or
under 2560x1440 with its 1920x1080 scene, whole MiB above, the scene adding its own share) and the rewrite of a HeapDef
built here (a BYML: Heaps -> <name> -> Size): both sizes grow by the same amount in place, the file's size unchanged,
another heap untouched, and a table without those heaps or not a BYML left alone.

Run with python -I -B tests/test_totk_heap.py [--cc clang].
"""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]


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
    puts("ok");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    src = (ROOT / "host/totk_heap.c").read_text(encoding="utf-8")
    start = src.index("enum { GAME_PW")
    end = src.index("/* The game folder, with its separator */")
    growth = src[start:end]
    quality = (ROOT / "host/totk_quality.c").read_text(encoding="utf-8")
    grass = block(quality, "uint32_t hos_totk_grass_heap_kib(uint32_t kib, int pct) {")
    fixture = FIXTURE.replace("GRASS", grass).replace("GROWTH", growth)
    with tempfile.TemporaryDirectory(prefix="totk-heap-") as tmp:
        t = Path(tmp)
        (t / "heapdef.byml").write_bytes(byml({"DynamicTextureAllocatorMem": 212992, "Graphics": 403456, "Sound": 4096,
                                                         "草": 9318}))
        (t / "other.byml").write_bytes(byml({"Sound": 4096}))
        (t / "fixture.c").write_text(fixture, encoding="utf-8")
        exe = t / "fixture.exe"
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", str(t / "fixture.c"), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe), str(t / "heapdef.byml"), str(t / "other.byml")], check=True)
    print("PASS: TotK's dynamic texture heap grows with a picture over 2560x1440")


if __name__ == "__main__":
    main()
