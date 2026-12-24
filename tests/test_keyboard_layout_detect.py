"""The Keyboard layout row's Auto reads the keyboard the game's keys are read with (host/nn_hid.c hos_keyboard_layout), no
game.

Windows names a letter key by the layout of the thread whose input it is, and may keep a layout per app: the app the game was
started from can type AZERTY while the game's window types US QWERTY. hos_keyboard_layout says -1 until a window of the game's
process is in front, then that window's thread's layout; never the caller's own or another app's.

It is cut out of nn_hid.c and compiled against stand-ins for user32: the caller on the default input language, another app's
window and the game's, each thread on its own layout, each layout's keys at the US Q, W, E, R and Y places. (Longshot b7f6fdeab's
host/tests/input/keyboard_layout_detect.c.)

python -I -B tests/test_keyboard_layout_detect.py [--cc clang]
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

BEFORE = r'''
#include <stdio.h>
#ifndef _WIN32
#define _WIN32 1   /* (the Windows half of the cut: user32 is the stand-ins below) */
#endif
typedef unsigned int UINT;
typedef unsigned long DWORD;
typedef const struct Window *HWND;
typedef const UINT *HKL;
#define MAPVK_VSC_TO_VK 1u
#define VK_OEM_COMMA 0xBCu
/* the keys at scan codes 0x10 to 0x15 (the US Q W E R T Y places) of US, AZERTY, QWERTZ, Dvorak and Colemak */
static const UINT layouts[5][6] = {
    {'Q', 'W', 'E', 'R', 'T', 'Y'},
    {'A', 'Z', 'E', 'R', 'T', 'Y'},
    {'Q', 'W', 'E', 'R', 'T', 'Z'},
    {0xDE, VK_OEM_COMMA, 0xBE, 'P', 'Y', 'F'},
    {'Q', 'W', 'F', 'P', 'G', 'J'},
};
struct Window { DWORD thread, pid; };
static const struct Window game = {7, 1}, other = {9, 2};
static HWND front;
static int caller_layout, game_layout, other_layout;
static HWND GetForegroundWindow(void) { return front; }
static DWORD GetWindowThreadProcessId(HWND w, DWORD *pid) { return *pid = w->pid, w->thread; }
static DWORD GetCurrentProcessId(void) { return 1; }
static HKL GetKeyboardLayout(DWORD thread) {
    return layouts[thread == 7 ? game_layout : thread == 9 ? other_layout : caller_layout];
}
static UINT MapVirtualKeyExW(UINT code, UINT map, HKL hkl) {
    return map == MAPVK_VSC_TO_VK && code >= 0x10 && code <= 0x15 ? hkl[code - 0x10] : 0;
}
'''
AFTER = r'''
static int wrong;
static void check(int want, int line) {
    const int got = hos_keyboard_layout();
    if (got != want) printf("line %d: %d, not %d\n", line, got, want), wrong = 1;
}
#define CHECK(want) check(want, __LINE__)
int main(void) {
    for (caller_layout = 0; caller_layout < 5; caller_layout++) CHECK(-1);   /* no window in front, whatever the caller's */
    caller_layout = 0, other_layout = 1, front = &other;
    CHECK(-1);   /* the app the game was started from */
    front = &game;
    CHECK(0);
    for (game_layout = 0; game_layout < 5; game_layout++) other_layout = (game_layout + 1) % 5, CHECK(game_layout);
    return wrong;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default='cc')
    cc = parser.parse_args().cc
    text = (ROOT / 'host/nn_hid.c').read_text(encoding='utf-8')
    start = text.index('int hos_keyboard_layout(void) {')
    cut = text[start:text.index('\n}\n', start) + 3]
    with tempfile.TemporaryDirectory(prefix='keyboard-layout-') as tmp:
        source, exe = Path(tmp) / 'layout.c', Path(tmp) / 'layout.exe'
        source.write_text(BEFORE + cut + AFTER, encoding='utf-8')
        subprocess.run([cc, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', str(source), '-o', str(exe)], check=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit('FAIL: ' + r.stdout)
    print("ok: the keyboard of the game's window, once it is in front")


if __name__ == '__main__':
    main()
