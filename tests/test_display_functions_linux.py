"""What a Linux build leaves out has a stand-in for each function the rest calls, and the SDL window says the mouse's use.

A Linux build compiles host/posix's files in place of host/display.c, mf_av1.c and rx_nowgpu.c (builder/crates/
build-compile/src/plan.rs, host_sources). A function added to one of those and called elsewhere links on Windows and
stops every Linux build at its link (issue 24: hos_mouse_hand_ns). The sources' text shows it on any system.

And hos_mouse_hand_ns itself (host/nn_hid.c: whether the mouse or a pad was used last), cut out of
host/posix/display_sdl.c with its event cases and run: a move, captured or free, a button and the wheel each stamp it,
as host/display.c does; the first point after a resize does not.

python -I -B tests/test_display_functions_linux.py [--cc clang]
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between, block  # noqa: E402

DEFINED = re.compile(r"^(?!static\b|typedef\b|extern\b|else\b|return\b)[A-Za-z_][\w \t*]*?[ *](\w+)\([^;{}]*\)\s*\{", re.M)


def code(path):
    """The file without its comments, literals and what `#ifdef _WIN32` keeps from Linux (no call is made there)"""
    text = path.read_text(encoding="utf-8", errors="replace")
    text = re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', " ", text, flags=re.S)
    kept, windows = [], []   # (for each open #if: True in a part Windows alone has, False in Linux's, None: not about it)
    for line in text.split("\n"):
        if m := re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line):
            word, rest = m.group(1), m.group(2).strip()
            if word.startswith("if"):
                about = re.fullmatch(r"(!?)\s*(?:defined\s*\(?\s*)?_WIN32\s*\)?", rest)
                windows.append(word != "ifndef" and not about.group(1) if about else None)
            elif word == "endif" and windows:
                windows.pop()
            elif windows and windows[-1] is not None:
                windows[-1] = not windows[-1]
        elif True not in windows:
            kept.append(line)
    return "\n".join(kept)


def symbols():
    plan = (ROOT / "builder/crates/build-compile/src/plan.rs").read_text(encoding="utf-8")
    m = re.search(r"linux && matches!\(f, ([^)]*)\)", plan)
    if not m:
        raise SystemExit("plan.rs's host_sources no longer names what a Linux build leaves out: update this check")
    out = [ROOT / "host" / n for n in re.findall(r'"([^"]+)"', m.group(1))]
    built = [f for f in sorted((ROOT / "host").glob("*.c")) if f not in out]
    built += [f for d, p in (("host/posix", "*.c"), ("game", "*.c"), ("game", "*.cpp"), ("gpu/vk", "*.cpp")) for f in sorted((ROOT / d).glob(p))]
    text = {f: code(f) for f in built}
    there = {n for t in text.values() for n in DEFINED.findall(t)}
    bad = []
    for left_out in out:
        names = set(DEFINED.findall(code(left_out)))
        if not names:
            raise SystemExit(f"no function found in {left_out.name}: update this check")
        for name in sorted(names - there):
            users = [f.relative_to(ROOT).as_posix() for f, t in text.items() if re.search(rf"\b{name}\s*\(", t)]
            if users:
                bad.append(f"{name} (host/{left_out.name}), called in {', '.join(users)}")
    if bad:
        raise SystemExit("functions a Linux build calls and does not have (host/posix needs them):\n  " + "\n  ".join(bad))
    print(f"PASS: every function of {', '.join(f.name for f in out)} that Linux's files call is in one of them")


STAND_INS = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
typedef int32_t LONG;
typedef int64_t LONG64;
#define InterlockedExchangeAdd(p, v) __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST)
#define InterlockedExchange64(p, v) __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST)
#define InterlockedCompareExchange64(p, v, c) __atomic_load_n(p, __ATOMIC_SEQ_CST)
enum { HOS_SDL_EV_MOUSE_DOWN, HOS_SDL_EV_MOUSE_UP, HOS_SDL_EV_MOUSE_WHEEL, HOS_SDL_EV_MOUSE_MOTION, HOS_SDL_EV_TEXT };
static int64_t now = 1;
static int64_t hos_now_ns(void) { return now; }
int64_t hos_player_input_ns(void) { return 0; }
static int mouse_captured, menu_open, ptr_in, ptr_held, renderer;
static LONG mouse_moved, mouse_dx, mouse_dy;
static int sdl_button_bit(int b) { return 1 << b; }
static void mouse_capture(int on) { mouse_captured = on; }
static void pointer_publish_at(float x, float y, int b, int w) { (void)x, (void)y, (void)b, (void)w; }
static void pointer_update(int b, int w) { (void)b, (void)w; }
static void hos_sdl_mouse_position(float *x, float *y) { *x = *y = 0; }
static int hos_posix_window[1] = {1};
typedef struct { int type, button; float x, y, dx, dy, wheel; } Event;
"""
CASES = r"""
static void event(Event e) {
    switch (e.type) {
%s
    }
}
static int failed;
static void want(const char *what, Event e, int stamps) {
    const int64_t before = hos_mouse_hand_ns();
    now += 1000;
    event(e);
    const int did = hos_mouse_hand_ns() == now && before != now;
    if (did != stamps) failed = 1, printf("FAIL: %%s: %%s\n", what, did ? "said the hand's" : "not said");
}
int main(void) {
    want("the first point", (Event){HOS_SDL_EV_MOUSE_MOTION, .x = 50, .y = 50}, 0);
    want("a free move", (Event){HOS_SDL_EV_MOUSE_MOTION, .x = 90, .y = 90, .dx = 40}, 1);
    want("the cursor at rest", (Event){HOS_SDL_EV_MOUSE_MOTION, .x = 90, .y = 90}, 0);
    want("a click", (Event){HOS_SDL_EV_MOUSE_DOWN, .button = 1}, 1);
    want("a button let go", (Event){HOS_SDL_EV_MOUSE_UP, .button = 1}, 0);
    want("the wheel", (Event){HOS_SDL_EV_MOUSE_WHEEL, .wheel = 1}, 1);
    mouse_captured = 1;
    want("a captured move", (Event){HOS_SDL_EV_MOUSE_MOTION, .dx = 3}, 1);
    return failed;
}
"""


def hand(cc):
    source = (ROOT / "host/posix/display_sdl.c").read_text(encoding="utf-8")
    if "hos_mouse_hand_ns(void)" not in source:
        raise SystemExit("host/posix/display_sdl.c has no hos_mouse_hand_ns: the mouse's use is never said on Linux")
    parts = [between(source, "static int gm_shown = 1", "/* (longshot, MkwVkHost.cursor"),
             CASES % between(source, "                case HOS_SDL_EV_MOUSE_DOWN:\n                    ptr_in = 1;",
                             "                case HOS_SDL_EV_TEXT:")]
    with tempfile.TemporaryDirectory(prefix="mouse-hand-") as tmp:
        c, exe = Path(tmp) / "t.c", Path(tmp) / ("t.exe" if os.name == "nt" else "t")
        c.write_text(STAND_INS + "\n".join(parts), encoding="utf-8")
        r = subprocess.run([cc, "-std=gnu11", "-w", str(c), "-o", str(exe), "-lm"], capture_output=True, text=True)
        if r.returncode:
            raise SystemExit("the cut does not compile:\n" + r.stderr[:1500])
        r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
    if r.returncode:
        raise SystemExit(r.stdout.strip())
    print("PASS: a move, a button and the wheel say the mouse was used, on Linux too")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    args = parser.parse_args()
    failed = []
    for check in (symbols, lambda: hand(shutil.which(args.cc) or args.cc)):
        try:
            check()
        except SystemExit as e:
            failed.append(str(e))
    if failed:
        raise SystemExit("\n".join(failed))


if __name__ == "__main__":
    main()
