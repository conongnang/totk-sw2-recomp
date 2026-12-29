"""HOS_TOTK_ROOM_MB (host/hos_mem.c room_more, told_used): the room TotK is told it has left for its resources, with no game.

A diagnostic for GitHub issue 31: less room measures how near its panic Blood Moon a place runs, more shows whether a
Blood Moon was for want of it. The room is the console's before the game's heap is made, so that the heap keeps its size;
after it N MB more or less, and more room runs out too: taken off a figure that stops at the console's total, it never did,
and run more512 mapped 1,824 MB where 1,589 were allowed.

python -I -B tests/test_totk_room_switch.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LOCK() ((void)0)
#define UNLOCK() ((void)0)
#define MB (1ull << 20)
static uint64_t hos_total_memory = 9809 * MB, hos_heap_size, hos_program_size = 77 * MB, mapped_bytes, output_boot_bytes;
static int totk = 1;
static int hos_game_is_totk(void) { return totk; }
static void hos_log(const char *f, ...) { (void)f; }
static uint64_t hos_used_memory(uint64_t base) {
    const uint64_t used = base + hos_heap_size + mapped_bytes;
    return used < hos_total_memory ? used : hos_total_memory;
}
static const char *env;
static char *fake_getenv(const char *n) { return strcmp(n, "HOS_TOTK_ROOM_MB") ? NULL : (char *)env; }
#define getenv fake_getenv
CUT
#define CHECK(c) do { if (!(c)) { printf("FAIL (%s): %s, room %llu MB\n", argv[1], #c, (unsigned long long)(hos_room_left() / MB)); return 1; } } while (0)
int main(int argc, char **argv) {
    (void)argc, (void)output_boot_bytes;
    env = argv[1];
    totk = argv[2][0] == '1';
    const long long more = totk ? atoll(env) : 0;
    CHECK(hos_room_left() == 9716 * MB);   /* (no heap yet: the console's, so the heap's size stays) */
    hos_heap_size = 8638 * MB;
    CHECK(hos_room_left() == (1078 + more) * MB);
    mapped_bytes = 700 * MB;
    CHECK(hos_room_left() == (378 + more) * MB);
    mapped_bytes = 4000 * MB;
    CHECK(hos_room_left() == 0);
    return 0;
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", default="clang")
    args = ap.parse_args()
    src = (ROOT / "host/hos_mem.c").read_text(encoding="utf-8")
    start = src.index("static int64_t room_more(void)")
    line = "uint64_t hos_room_left(void)"
    cut = src[start:src.index("\n", src.index(line))]
    with tempfile.TemporaryDirectory(prefix="totk-room-") as tmp:
        c, exe = Path(tmp) / "fixture.c", Path(tmp) / "fixture.exe"
        c.write_text(FIXTURE.replace("CUT", cut), encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        for env, totk in (("0", "1"), ("-300", "1"), ("512", "1"), ("512", "0")):
            subprocess.run([str(exe), env, totk], check=True)
    print("PASS: HOS_TOTK_ROOM_MB moves the room alone, and it still runs out")


if __name__ == "__main__":
    main()
