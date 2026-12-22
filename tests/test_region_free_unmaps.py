"""FreeAddressRegion unmaps the pages still mapped in the region, and they leave the used memory the game is told
(host/hos_mem.c hos_region_free, region_free_unmap_locked).

On the console nn::os::FreeAddressRegion takes the region's mapped pages with it. TotK's resource memory relies on that:
it frees a large block with FreeAddressRegion alone, no FreeMemoryPages first, and sizes what it may still map as
total - used (QueryMemoryInfo). The host kept those pages counted (mapped_bytes, hos_used_memory), so each block loaded
and freed stayed "used": after a few loads the game read no room left, raised its memory shortage flag, and started its
panic Blood Moon at each load (docs/totk/branch-bloodmoon.md). The actual page count (pages_count_locked, its bits),
hos_used_memory and hos_region_free are compiled with stand-ins for the rest:

- pages mapped in a region and the region freed: the mapped count and the used memory are back where they were;
- pages freed with FreeMemoryPages first, then the region: nothing is taken off twice;
- a region freed with none of its pages mapped leaves the count of another region's pages alone;
- a free of an address that is no region changes nothing.

On main the count stays up after the free (the first check fails).

python -I -B tests/test_region_free_unmaps.py [--cxx clang++]
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import block, between, CutError   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOS_GUEST_SPACE (1ULL << 39)
typedef struct { uint64_t addr, size; int freeing; } Range;
static Range room[8];
static Range *regions = room;
static int nregions;
static int locked;
#define LOCK() (locked++)
#define UNLOCK() (locked--)
static void given_back_locked(uint64_t a, uint64_t n, int back) { (void)a, (void)n, (void)back; }   /* (the pages given back, for the capture's copies) */
static uint64_t hos_heap_size = 0x100000000ULL, hos_total_memory = 9809ULL << 20, mapped_bytes, mapped_peak, mapped_logged;
static uint64_t output_boot_bytes;
static void hos_log(const char *f, ...) { (void)f; }
static int env_on(const char *name) { (void)name; return 0; }
static void pages_mark_used_locked(uint64_t addr, uint64_t size) { (void)addr, (void)size; }
static void discard_pages(uint64_t addr, uint64_t size) { (void)addr, (void)size; }
static int hos_output_page_change_begin(uint64_t addr, uint64_t size) { (void)addr, (void)size; return 1; }
static void hos_output_page_change_end(void) {}
static int hos_vcore_away(void) { return 0; }
static void hos_vcore_back(void) {}
static int64_t pages_count_locked(uint64_t addr, uint64_t size, int map);
static void pages_report_locked(void);
void hos_region_free(uint64_t addr);

@PAGES@

@USED@

@UNMAP@

@FREE@

static int bad;
static void check(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); bad = 1; } }
static void map(uint64_t a, uint64_t n) { mapped_bytes += (uint64_t)pages_count_locked(a, n, 1); }   /* (AllocateMemoryPages) */
static void unmap(uint64_t a, uint64_t n) { mapped_bytes -= (uint64_t)pages_count_locked(a, n, 0); } /* (FreeMemoryPages) */
static void region(int i, uint64_t a, uint64_t n) { regions[i].addr = a, regions[i].size = n, regions[i].freeing = 0; }
int main(void) {
    const uint64_t base = 98ULL << 20, before = hos_used_memory(base);
    nregions = 2;
    region(0, 0x7F00000000ULL, 0x4000000);   /* (64 MB: the resource memory's large block) */
    region(1, 0x7E00000000ULL, 0x100000);
    map(0x7F00000000ULL, 0x4000000);
    map(0x7E00000000ULL, 0x100000);
    check(mapped_bytes == 0x4100000 && hos_used_memory(base) == before + 0x4100000, "(the pages count as used once mapped)");
    hos_region_free(0x7F00000000ULL);
    check(mapped_bytes == 0x100000, "a region freed with its pages mapped takes them off the count of mapped pages");
    check(hos_used_memory(base) == before + 0x100000, "a region freed with its pages mapped takes them off the used memory");
    check(nregions == 1 && regions[0].addr == 0x7E00000000ULL && locked == 0, "(the region left the list, the lock let go)");

    unmap(0x7E00000000ULL, 0x100000);
    check(mapped_bytes == 0, "(FreeMemoryPages took its pages off)");
    hos_region_free(0x7E00000000ULL);
    check(mapped_bytes == 0 && hos_used_memory(base) == before, "pages freed with FreeMemoryPages first are not taken off twice");

    nregions = 2;
    region(0, 0x7F00000000ULL, 0x200000);
    region(1, 0x7E00000000ULL, 0x200000);
    map(0x7E00000000ULL, 0x200000);
    hos_region_free(0x7F00000000ULL);
    check(mapped_bytes == 0x200000, "a region with no pages mapped leaves another region's pages counted");
    hos_region_free(0x7D00000000ULL);
    check(mapped_bytes == 0x200000 && nregions == 1, "an address that is no region changes nothing");

    /* many loads and frees, as TotK's resource memory makes them: the used memory does not creep up */
    for (int k = 0; k < 64; k++) {
        nregions = 2;
        region(0, 0x7F00000000ULL, 0x8000000);
        map(0x7F00000000ULL, 0x8000000);
        hos_region_free(0x7F00000000ULL);
    }
    check(mapped_bytes == 0x200000 && hos_used_memory(base) == before + 0x200000,
          "64 loads of 128 MB, each freed with its region: the used memory is back where it was (8 GB lost before)");
    if (!bad) puts("ok");
    return bad;
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    parser.add_argument("--source", type=Path, default=ROOT / "host/hos_mem.c")
    args = parser.parse_args()
    src = args.source.read_text(encoding="utf-8")
    pages = between(src, "#define PAGES_LEAF_SHIFT", "/* (longshot) what the game is told it uses")
    try:   # (main has no such function: its free keeps the pages counted, which the checks then show)
        unmap = block(src, "static uint64_t region_free_unmap_locked(")
    except CutError:
        unmap = ""
    fixture = (HARNESS.replace("@PAGES@", pages).replace("@USED@", block(src, "uint64_t hos_used_memory(uint64_t base) {"))
               .replace("@UNMAP@", unmap).replace("@FREE@", block(src, "void hos_region_free(uint64_t addr) {")))
    compiler = shutil.which(args.cxx)
    if not compiler:
        raise SystemExit("C++ compiler not found: " + args.cxx)
    with tempfile.TemporaryDirectory(prefix="region-free-unmaps-") as temporary:
        folder = Path(temporary)
        (folder / "fixture.cpp").write_text(fixture, encoding="utf-8")
        exe = folder / ("fixture.exe" if os.name == "nt" else "fixture")
        subprocess.run([compiler, "-std=c++17", "-O1", "-w", str(folder / "fixture.cpp"), "-o", str(exe)], check=True,
                       timeout=120)
        result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        print(result.stdout, end="")
        if result.returncode or "ok" not in result.stdout:
            raise SystemExit("FreeAddressRegion keeps the pages mapped in its region counted as used memory")


if __name__ == "__main__":
    main()
