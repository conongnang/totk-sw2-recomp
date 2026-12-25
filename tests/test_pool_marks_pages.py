"""A page the game wrote before it made a GPU memory pool there is reported written when the pool is made
(host/mark_bitmap.c hos_gpu_pages_set).

The lifted code marks a store only on a page the GPU can read, by the bitmap this file keeps. The bytes of a page the
game fills first and makes a pool over afterwards are written with no mark. The renderer copies guest memory into VRAM in
pieces larger than a pool (4 MB imports, 64 KB blocks of a sparse mirror): where a neighbouring pool had the piece copied
before those bytes came, nothing told it that they had changed, and the GPU read what lay there before, for as long as the
game did not write the page again: a mesh made of old bytes, so a body that is not seen, with no line in the log.

The fixture is host/mark_bitmap.c as it is, over a small guest space, with a store as the lifted code makes it (the bytes,
then a mark where the page's bit is set), and a renderer's copy of the space brought up to date from the marks alone. After
each pool is made the copy must hold what the game wrote. A pool made again over pages that were the GPU's before marks
nothing (their writes were marked as they were made), nor are pages outside the pool marked, but for the one before it: its
bit is set too (a store there may cross into the pool), so a pool of its own later would not find it new. HOS_POOL_MARK=0
is the old way: the same sequence leaves the copy with the old bytes.

python -I -B tests/test_pool_marks_pages.py [--cc gcc]
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "gcc"]
ROOT = Path(__file__).resolve().parents[1]

HOS_H = r'''
#pragma once
#include <stddef.h>
#include <stdint.h>
#define HOS_GUEST_SPACE (1ULL << 24)                 /* (16 MB: 4096 pages) */
#define A64_DIRTY_PAGES (HOS_GUEST_SPACE >> 12)
extern uint8_t a64_gpu_pages[A64_DIRTY_PAGES / 8];
#define A64_GPU_PAGES a64_gpu_pages
extern uint8_t guest[HOS_GUEST_SPACE];
#define GP(a) ((void *)(guest + (uint64_t)(a)))
void hos_mark_written(const void *p, size_t n);
#define HOS_WRITTEN(p, n) hos_mark_written((p), (n))
'''

MAIN_C = r'''
#include "hos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
uint8_t a64_gpu_pages[A64_DIRTY_PAGES / 8];
uint8_t guest[HOS_GUEST_SPACE];
static uint8_t copy[HOS_GUEST_SPACE], dirty[A64_DIRTY_PAGES];
void hos_gpu_pages_set(uint64_t at, uint64_t size);
void hos_mark_written(const void *p, size_t n) {
    const uint64_t a = (uint64_t)((const uint8_t *)p - guest);
    if (n) for (uint64_t q = a >> 12; q <= (a + n - 1) >> 12 && q < A64_DIRTY_PAGES; q++) dirty[q] = 1;
}
/* the lifted code's store: the byte, then the mark where the GPU can read the page */
static void store(uint64_t a, uint8_t v) {
    guest[a] = v;
    if (a64_gpu_pages[a >> 15] >> (a >> 12 & 7) & 1) dirty[a >> 12] = 1;
}
static int synced(void) {   /* the copy brought up to date from the marks: how many pages it took */
    int n = 0;
    for (uint64_t q = 0; q < A64_DIRTY_PAGES; q++)
        if (dirty[q]) memcpy(copy + (q << 12), guest + (q << 12), 4096), dirty[q] = 0, n++;
    return n;
}
static int bit(uint64_t page) { return a64_gpu_pages[page >> 3] >> (page & 7) & 1; }
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); return 1; } } while (0)
int main(int argc, char **argv) {
    const int marks = argc > 1 && atoi(argv[1]);
    /* a pool at 0x100000 has its whole 64 KB block copied; a mesh is then written beside it and a pool made over it */
    hos_gpu_pages_set(0x100000, 0x2000);
    synced();
    memcpy(copy + 0x100000, guest + 0x100000, 0x10000);
    for (uint64_t a = 0x103000; a < 0x106000; a += 64) store(a, 7);
    CHECK(synced() == 0);                                  /* (no page of it was the GPU's) */
    hos_gpu_pages_set(0x103010, 0x2ff0);
    CHECK(bit(0x103) && bit(0x104) && bit(0x105) && !bit(0x106));
    CHECK(dirty[0x102] == marks && !dirty[0x101] && !dirty[0x106]);
    const int took = synced();
    if (!marks) {                                          /* (HOS_POOL_MARK=0: the copy keeps the old bytes) */
        CHECK(took == 0 && copy[0x103000] == 0);
        return 0;
    }
    CHECK(took == 4 && !memcmp(copy + 0x100000, guest + 0x100000, 0x10000));
    /* written again, it is marked as any GPU page; a second pool there marks nothing */
    store(0x104000, 9);
    CHECK(synced() == 1 && copy[0x104000] == 9);
    hos_gpu_pages_set(0x103000, 0x3000);
    CHECK(synced() == 0);
    /* a pool partly over pages that are the GPU's: the new ones alone, at a bit's, a byte's and many bytes' reach */
    hos_gpu_pages_set(0x104000, 0x4000);
    CHECK(dirty[0x106] && dirty[0x107] && !dirty[0x108] && !dirty[0x105]);
    CHECK(synced() == 2);
    for (uint64_t a = 0x201000; a < 0x4ff000; a += 4096) store(a, 3);
    hos_gpu_pages_set(0x300000, 0x8000);                   /* (one whole byte of it was the GPU's before) */
    CHECK(dirty[0x2ff] && dirty[0x300] && dirty[0x307] && !dirty[0x308] && synced() == 9);
    store(0x2ff000, 5);                                    /* (the page before it: marked from then on) */
    CHECK(synced() == 1);
    hos_gpu_pages_set(0x201000, 0x2fe000);
    CHECK(!dirty[0x1ff] && !dirty[0x4ff] && dirty[0x201] && dirty[0x4fe] && !dirty[0x300] && !dirty[0x307] && dirty[0x308]);
    CHECK(synced() == 0x2ff - 9 && !memcmp(copy + 0x201000, guest + 0x201000, 0x2fe000));
    /* the page before a pool made a pool's own later: all it was given since its bit was set is marked */
    CHECK(bit(0x200) && !bit(0x1ff));
    hos_gpu_pages_set(0x200000, 0x1000);
    CHECK(!dirty[0x200] && dirty[0x1ff] && synced() == 1);
    /* the first page of all, the space's end, and nothing */
    hos_gpu_pages_set(0, 0x1000);
    CHECK(dirty[0] && synced() == 1);
    hos_gpu_pages_set(HOS_GUEST_SPACE - 0x1000, 0x1000);
    CHECK(dirty[A64_DIRTY_PAGES - 1] && synced() == 2);
    hos_gpu_pages_set(0x700000, 0);
    CHECK(synced() == 0 && !bit(0x700));
    return 0;
}
'''


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--cc", default="gcc")
    cc = ap.parse_args().cc
    source = (ROOT / "host" / "mark_bitmap.c").read_text(encoding="utf-8").replace('"hos.h"', '"fixture_hos.h"')
    source = source.replace('"../gpu/vk/compat/longshot_env.h"', f'"{(ROOT / "gpu/vk/compat/longshot_env.h").as_posix()}"')
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        d = Path(d)
        (d / "fixture_hos.h").write_text(HOS_H, encoding="utf-8")
        (d / "hos.h").write_text(HOS_H, encoding="utf-8")
        (d / "mark_bitmap.c").write_text(source, encoding="utf-8")
        (d / "main.c").write_text(MAIN_C, encoding="utf-8")
        exe = d / "t.exe"
        subprocess.run([cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", f"-I{d}", str(d / "main.c"),
                        str(d / "mark_bitmap.c"), "-o", str(exe)], check=True)
        failed = 0
        for value, marks in ((None, "1"), ("1", "1"), ("0", "0")):
            env = {k: v for k, v in os.environ.items() if k != "HOS_POOL_MARK"}
            if value is not None:
                env["HOS_POOL_MARK"] = value
            r = subprocess.run([str(exe), marks], env=env)
            print(f"HOS_POOL_MARK {'unset' if value is None else value}: {'ok' if not r.returncode else 'FAILED'}")
            failed |= r.returncode
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
