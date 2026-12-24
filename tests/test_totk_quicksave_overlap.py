"""A quick save and a quick load never overlap (host/totk_quicksave.c, compiled whole with a made-up game).

The game here is a few words of guest memory with the code the file checks for, an AutoSaveMgr that takes every request,
and a clock and a present count the check moves. The quick save's folder is a real one under a temporary folder.

- quick save (F6) while a quick load's files are still being read: refused with a line in the log, no autosave asked of
  the game, the quick save's folder and the reads' redirect left as they are; so is a second quick load (F7);
- once the load is over, F6 saves again and the quick save is the new one;
- a quick load whose presses never reached the load (no file read) holds the keys for as long as its reads could still
  begin, not for the redirect's whole two minutes, and the redirect ends before the quick save starts.

python -I -B tests/test_totk_quicksave_overlap.py [--cc CC] [--source host/totk_quicksave.c]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
RUN_ALL_SKIP = {"linux": "the quick save's folders are Windows paths"}
ROOT = Path(__file__).resolve().parents[1]

A64 = r'''
#ifndef A64_H
#define A64_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef struct GuestContext { uint64_t x[32]; } Ctx;
void *test_ptr(uint64_t a);
#define A64_PTR(a) test_ptr(a)
#endif
'''
HARNESS = r'''
#include "@SOURCE@"

/* guest memory: 64 KB pages made as they are touched */
static struct { uint64_t page; void *mem; } pages[64];
void *test_ptr(uint64_t a) {
    for (int i = 0; i < 64; i++) {
        if (!pages[i].mem) pages[i].page = a >> 16, pages[i].mem = calloc(1, 65536);
        if (pages[i].page == a >> 16) return (char *)pages[i].mem + (a & 0xffff);
    }
    abort();
}
#define ROOT_AT 0x90000000ull
#define MGR_AT 0x90010000ull
#define VT_AT 0x90020000ull
#define FLAGS_AT 0x90030000ull
#define CAST_FN 0x91000000ull

static char saves[600], slot_dir[700], from[1200], logs[1 << 16];
static int64_t now = 1000000000;
static int key, hits, requests;
static uint32_t commits;
volatile LONG64 hos_present_count;

int hos_game_is_totk(void) { return 1; }
int hos_mem_region(uint64_t a, uint64_t n) { (void)a, (void)n; return 1; }
int game_has(uint64_t fn) { (void)fn; return 1; }
int game_call(Ctx *c, uint64_t fn, uint64_t sp, int n, const uint64_t *args, uint64_t *ret) {
    (void)c, (void)sp, (void)n, (void)args;
    *ret = fn == COMPONENT ? MGR_AT : 1;
    if (fn == AUTOSAVE_REQ) requests++, *(uint8_t *)GP(FLAGS_AT + 5) |= 1;
    return 1;
}
const LsSettings *game_settings(void) { return NULL; }
const char *hos_saves_root(void) { return saves; }
int hos_hid_key_down(int vk) { return vk == key; }
int64_t hos_now_ns(void) { return now; }
void hos_log(const char *fmt, ...) {
    const size_t at = strlen(logs);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(logs + at, sizeof logs - at - 1, fmt, ap);
    va_end(ap);
    strcat(logs, "\n");
}
uint32_t hos_fs_save_commits(char *slot, size_t cap, char *dir, size_t dir_cap) {
    if (slot) snprintf(slot, cap, "slot_02");
    if (dir) snprintf(dir, dir_cap, "%s", slot_dir);
    return commits;
}
void hos_fs_save_read_from(const char *dir) { snprintf(from, sizeof from, "%s", dir ? dir : ""); hits = 0; }
int hos_fs_save_read_from_hits(void) { return hits; }
#if defined(A64_WRITE_TRACK)
void hos_mark_written(const void *p, size_t n) { (void)p, (void)n; }
#endif

#define CHECK(x) do { if (!(x)) { printf("FAIL: line %d: %s\nlog:\n%s", __LINE__, #x, logs); return 1; } } while (0)
static void put(const char *path, const char *text) { FILE *f = fopen(path, "wb"); fputs(text, f); fclose(f); }
static const char *quick(void) {   /* (the quick save's progress.sav) */
    static char text[64];
    char path[1300];
    snprintf(path, sizeof path, "%s\\modstore\\quicksave\\slot\\progress.sav", saves);
    FILE *f = fopen(path, "rb");
    text[f ? fread(text, 1, sizeof text - 1, f) : 0] = 0;
    if (f) fclose(f);
    return text;
}
static void pad_read(void) { static Ctx c; int32_t stick[4] = {0}; hos_totk_quicksave_input(&c, 0, stick); }
static void press(int vk) { key = vk, pad_read(), key = 0, pad_read(); }
static int saved(const char *want) {   /* the autosave commits, and its copy, on a thread of its own, ends */
    commits++;
    for (int i = 0; i < 500; i++) {
        pad_read();
        if (!__atomic_load_n(&saving, __ATOMIC_ACQUIRE)) return !strcmp(quick(), want);
        Sleep(10);
    }
    return 0;
}
static void load_presses(void) {
    press(VK_F7);
    for (int i = 0; i < 5000 && m.step >= 0; i++) hos_present_count++, pad_read();
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    snprintf(saves, sizeof saves, "%s", argv[1]);
    snprintf(slot_dir, sizeof slot_dir, "%s\\slot_02", saves);
    CreateDirectoryA(slot_dir, NULL);
    char progress[800];
    snprintf(progress, sizeof progress, "%s\\progress.sav", slot_dir);
    for (size_t i = 0; i < sizeof expect / sizeof *expect; i++)
        for (int k = 0; k < 4; k++) G32(expect[i].at + 4 * (uint64_t)k) = expect[i].w[k];
    G64(ROOT_GOT) = ROOT_AT, G64(ROOT_AT) = ROOT_AT + 0x100;
    G64(MGR_AT) = VT_AT, G64(VT_AT) = CAST_FN, G64(MGR_AT + MGR_REQ_FLAGS) = FLAGS_AT;

    put(progress, "first");
    press(VK_F6);
    CHECK(requests == 1 && saved("first"));

    /* a load whose files are being read */
    load_presses();
    CHECK(m.step < 0 && from[0]);
    hits = 1;
    pad_read();
    put(progress, "second");
    press(VK_F6);
    CHECK(requests == 1);                 /* no autosave was asked for */
    CHECK(strstr(logs, "quicksave: not now: the game is still reading the quick save"));
    CHECK(from[0] && !strcmp(quick(), "first"));
    now += 3000000000LL, hits = 2;
    pad_read();
    press(VK_F7);
    CHECK(from[0] && m.step < 0);         /* the load goes on, the redirect with it */
    now += 9000000000LL;
    pad_read();
    CHECK(from[0]);
    now += 2000000000LL;
    pad_read();
    CHECK(!from[0]);                      /* quiet for ten seconds: over */
    CHECK(requests == 1);                 /* the refused key was dropped, not kept for now */
    press(VK_F6);
    CHECK(requests == 2 && saved("second"));

    /* a load that never read a file */
    load_presses();
    CHECK(from[0]);
    press(VK_F6);
    CHECK(requests == 2 && from[0]);
    now += 11000000000LL;
    put(progress, "third");
    press(VK_F6);
    CHECK(requests == 3 && !from[0] && saved("third"));
    printf("PASS: a quick save and a quick load do not overlap\n");
    return 0;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="clang")
    p.add_argument("--source", type=Path, default=ROOT / "host" / "totk_quicksave.c")
    a = p.parse_args()
    if sys.platform != "win32":
        print("SKIP: the quick save's folders are Windows paths")
        return
    with tempfile.TemporaryDirectory(prefix="totk-quicksave-") as tmp:
        tmp = Path(tmp)
        (tmp / "a64.h").write_text(A64, encoding="utf-8")
        (tmp / "test.c").write_text(HARNESS.replace("@SOURCE@", a.source.resolve().as_posix()), encoding="utf-8")
        exe = tmp / "test.exe"
        subprocess.run([a.cc, "-std=gnu11", "-O1", "-Wall", "-I", str(tmp), "-I", str(ROOT / "host"),
                        str(tmp / "test.c"), "-o", str(exe)], check=True)
        saves = tmp / "saves"
        saves.mkdir()
        sys.exit(subprocess.run([str(exe), str(saves)], timeout=60).returncode)


if __name__ == "__main__":
    main()
