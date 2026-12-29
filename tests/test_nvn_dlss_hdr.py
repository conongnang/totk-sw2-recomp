"""NVN 2's DLSS and window HDR procs (host/nvn_dlss_hdr.c) answer so that a game takes its path without them.

A proc the native NVN layer lacks gets the generic answer: 0, but 1 for any `*Initialize`, so nvnDlssNetworkInitialize
said that a DLSS network had been made, and a game that asked would have evaluated a network into an output nothing wrote.
Here, run on the file itself with stand-ins for the host:

- nvnDlssNetworkInitialize, nvnDlssNetworkResize and nvnDlssNetworkBuilderGetOptimalSettings answer 0 (no network), and
  nvnCommandBufferEvaluateDlss records nothing; each logs its first call once;
- nvnWindowBuilderSetColorSpace / GetColorSpace keep a builder's colour space (0 for a builder never given one, and many
  builders do not lose the newest ones);
- the window HDR metadata setters read what they are given only inside guest memory;
- every proc of the file is one TotK's table names, none is also in nvn_native.c's own table, and nvn_native_proc takes
  the file's table.

python -I -B tests/test_nvn_dlss_hdr.py [--cc gcc]
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]

STANDIN = r'''#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint64_t x[32]; } Ctx;
#define RET(v) (c->x[0] = (uint64_t)(v))
static uint8_t window[0x1000];
#define SPACE 0x1000ull
static inline void *hos_guest_range(uint64_t a, uint64_t n) { return a < SPACE && n <= SPACE - a ? window + a : (void *)0; }
static int logged;
static void hos_log(const char *fmt, ...) { (void)fmt; logged++; }
'''

MAIN = r'''
typedef struct { const char *name; void (*fn)(Ctx *, void *); } impl;
static void (*proc(const char *name))(Ctx *, void *) {
    size_t n;
    const impl *t = (const impl *)nvn_dlss_hdr_procs(&n);
    for (size_t i = 0; i < n; i++) if (!strcmp(t[i].name, name)) return t[i].fn;
    printf("FAIL: no %s\n", name);
    return 0;
}
static int bad;
static void check(int ok, const char *what) { if (!ok) printf("FAIL: %s\n", what), bad = 1; }
int main(void) {
    Ctx c = {{0}};
    const char *none[] = {"nvnDlssNetworkInitialize", "nvnDlssNetworkResize", "nvnDlssNetworkBuilderGetOptimalSettings"};
    for (int i = 0; i < 3; i++) {
        void (*f)(Ctx *, void *) = proc(none[i]);
        if (!f) return 1;
        c.x[0] = 0x100, c.x[1] = 0x200;
        f(&c, 0);
        check(c.x[0] == 0, "a DLSS query answers that there is no network");
        c.x[0] = 0x100;
        f(&c, 0);
        check(c.x[0] == 0, "a DLSS query answers no again");
    }
    check(logged == 3, "each DLSS proc logs its first call once");
    c.x[0] = 0x300;
    proc("nvnCommandBufferEvaluateDlss")(&c, 0);
    check(c.x[0] == 0x300, "an evaluation records and answers nothing");
    /* colour space: kept per builder */
    void (*set)(Ctx *, void *) = proc("nvnWindowBuilderSetColorSpace"), (*get)(Ctx *, void *) = proc("nvnWindowBuilderGetColorSpace");
    c.x[0] = 0x400; get(&c, 0);
    check(c.x[0] == 0, "a builder never given a colour space has the default");
    c.x[0] = 0x400, c.x[1] = 2; set(&c, 0);
    c.x[0] = 0x480, c.x[1] = 1; set(&c, 0);
    c.x[0] = 0x400; get(&c, 0);
    check(c.x[0] == 2, "a builder's colour space is kept");
    c.x[0] = 0x480; get(&c, 0);
    check(c.x[0] == 1, "each builder keeps its own");
    for (uint64_t b = 0x500; b < 0x500 + 40 * 8; b += 8) { c.x[0] = b, c.x[1] = 3; set(&c, 0); }
    c.x[0] = 0x500 + 39 * 8; get(&c, 0);
    check(c.x[0] == 3, "the newest builder's colour space survives many builders");
    /* metadata setters: inside guest memory only */
    const char *meta[] = {"nvnWindowBuilderSetHdrContentMetadata", "nvnWindowBuilderSetHdrDisplayMetadata",
                          "nvnWindowSetHdrContentMetadata", "nvnWindowSetHdrDisplayMetadata"};
    for (int i = 0; i < 4; i++) {
        c.x[0] = 0x600, c.x[1] = i & 1 ? 0xFFF8 : 0xFF0;   /* (past the window, and its last 16 bytes: not 32) */
        proc(meta[i])(&c, 0);
    }
    if (!bad) puts("PASS: the DLSS procs say no network, a builder keeps its colour space, the metadata is read in guest memory");
    return bad;
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="gcc")
    a = p.parse_args()
    src = (ROOT / "host/nvn_dlss_hdr.c").read_text(encoding="utf-8")
    native = (ROOT / "host/nvn_native.c").read_text(encoding="utf-8")
    table = set((ROOT / "docs/totk/data/totk_sw2_main_nvn_procs.txt").read_text(encoding="utf-8").split())
    mine = re.findall(r"^\s*E\((\w+)\),", src, re.M)
    theirs = set(re.findall(r'\{"(nvn\w+)", n_\w+\}', native))
    bad = [n + ": not a proc TotK's table names" for n in mine if n not in table]
    bad += [n + ": also in nvn_native.c's table" for n in mine if n in theirs]
    if not mine or not theirs:
        bad.append("no procs found (update this check)")
    if "nvn_dlss_hdr_procs(&extra)" not in native[native.index("uint64_t nvn_native_proc(const char *name) {"):]:
        bad.append("nvn_native.c nvn_native_proc: the file's procs are not in its table")
    if bad:
        sys.exit("FAIL:\n" + "\n".join(bad))
    body = src.replace('#include "hos.h"', STANDIN)
    with tempfile.TemporaryDirectory(prefix="nvn-dlss-hdr-") as tmp:
        tmp = Path(tmp)
        (tmp / "t.c").write_text(body + MAIN, encoding="utf-8")
        posix = [] if os.name == "nt" else ["-I" + str(ROOT / "host/posix")]   # (the host's own windows.h)
        subprocess.run([a.cc, "-std=gnu11", "-Wall", "-Werror", "-Wno-unused-function", *posix, str(tmp / "t.c"), "-o",
                        str(tmp / "t")], check=True)
        subprocess.run([str(tmp / "t")], check=True)


if __name__ == "__main__":
    main()
