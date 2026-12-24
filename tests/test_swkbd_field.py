"""The text entry window of nn::swkbd::ShowKeyboard (host/swkbd_window.c, host/swkbd_field.h): naming a horse; no game.

The field (host/swkbd_field.h), compiled alone: with TotK's limits a text stops at 9 characters and takes no '@' '%' '\\',
from the keys and from a paste; a pair of surrogates goes in and out whole; a controller alone writes a name, deletes and
confirms; an input held as the window opened does nothing until it is let go; a held move repeats; the grid goes round.

On Windows the window itself too (host/swkbd_window.c compiled with stand-ins for the game), over a window made far off the
screen that never takes the focus: what is typed there comes back to the thread that waits, a key held since before types
nothing, Esc cancels, the game's window takes clicks again afterwards, a controller names a horse, a quit ends the wait
though the game's window answers no message, and HOS_SWKBD_WINDOW=0 opens none.

The wiring is read from the sources: HOS_SWKBD_ANSWER is asked before the window, the quit reaches the window before the
renderer's close waits for frames, and the game gets no input while the window is up.

    python -I -B tests/test_swkbd_field.py [--cc clang] [--picture file.bmp]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]

CHECK = r'''
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
'''

FIELD = CHECK + r'''
#include "swkbd_field.h"
static SwkbdField f;
static int64_t now = 1000000000LL;
static int is(const char *want) {
    char b[SWKBD_MAX_UNITS * 3 + 1];
    swkbd_utf16_to_utf8(f.text, f.len, b, sizeof b);
    return !strcmp(b, want);
}
static void start(const char *text) {   /* TotK's limits at the stable */
    SwkbdAnswer a;
    memset(&a, 0, sizeof a);
    a.max_len = 9, a.disabled = 1u << 2 | 1u << 3 | 1u << 5;
    a.len = swkbd_utf8_to_utf16(text, a.text, SWKBD_MAX_UNITS);
    swkbd_field_start(&f, &a);
}
static int type(const char *s) {
    int did = SWKBD_NOTHING;
    for (; *s; s++) did = swkbd_field_unit(&f, (uint16_t)(unsigned char)*s);
    return did;
}
enum { A = HOS_PAD_SOUTH, B = HOS_PAD_EAST };
static int look(uint64_t raw) { return swkbd_field_pad(&f, raw, now += 16000000, A, B); }
static int tap(int input) { const int did = look(1ULL << input); look(0); return did; }
/* the controller's way to a cell and its key, steps only */
static int key(int row, int col) {
    while (f.row != row) tap(f.row < row ? HOS_PAD_DOWN : HOS_PAD_UP);
    while (row == 4 ? f.col / 2 != col / 2 : f.col != col) tap(f.col < col ? HOS_PAD_RIGHT : HOS_PAD_LEFT);
    return tap(A);
}
int main(void) {
    start("");
    CHECK(type("Roach") == SWKBD_CHANGED && is("Roach"));
    CHECK(type("@") == SWKBD_REFUSED && type("%") == SWKBD_REFUSED && type("\\") == SWKBD_REFUSED && is("Roach"));
    CHECK(type(" the 2nd") == SWKBD_REFUSED && is("Roach the") && f.len == 9);
    CHECK(swkbd_field_delete(&f) == SWKBD_CHANGED && is("Roach th"));
    /* a paste: cleaned, cut, a pair never split */
    start("");
    const uint16_t pasted[] = {'E', '@', 'p', 'o', '%', 'n', 'a', '!', '!', '!', 0xd83d, 0xdc34, 'x'};
    CHECK(swkbd_field_put(&f, pasted, 13) == SWKBD_CHANGED && is("Epona!!!") && f.len == 8);
    /* a pair from the keyboard, half by half, and off again whole; half of one is nothing */
    start("Ab");
    CHECK(swkbd_field_unit(&f, 0xd83d) == SWKBD_NOTHING && f.len == 2);
    CHECK(swkbd_field_unit(&f, 0xdc34) == SWKBD_CHANGED && f.len == 4);
    CHECK(swkbd_field_delete(&f) == SWKBD_CHANGED && is("Ab"));
    CHECK(swkbd_field_unit(&f, 0xdc34) == SWKBD_REFUSED && is("Ab"));
    /* nothing typed: the game's "not named"; a least length refuses it */
    start("");
    CHECK(swkbd_field_delete(&f) == SWKBD_REFUSED && swkbd_field_confirm(&f) == SWKBD_OK);
    f.min_len = 2;
    type("a");
    CHECK(swkbd_field_confirm(&f) == SWKBD_REFUSED && type("b") == SWKBD_CHANGED && swkbd_field_confirm(&f) == SWKBD_OK);
    /* a controller alone, A still held from the talk: nothing until it is let go */
    start("");
    CHECK(look(1ULL << A) == SWKBD_NOTHING && look(1ULL << A) == SWKBD_NOTHING && look(0) == SWKBD_NOTHING && is(""));
    CHECK(key(1, 3) == SWKBD_CHANGED && key(1, 8) == SWKBD_CHANGED && key(2, 0) == SWKBD_CHANGED && is("Roa"));   /* (a capital first) */
    CHECK(tap(B) == SWKBD_CHANGED && is("Ro"));
    CHECK(tap(HOS_PAD_LSHOULDER) == SWKBD_CHANGED && key(2, 0) == SWKBD_CHANGED && key(2, 0) == SWKBD_CHANGED && is("RoAa"));
    CHECK(key(4, 2) == SWKBD_CHANGED && key(0, 1) == SWKBD_CHANGED && is("RoAa 2"));
    CHECK(key(4, 4) == SWKBD_CHANGED && is("RoAa "));
    CHECK(key(4, 6) == SWKBD_CANCEL && key(4, 8) == SWKBD_OK && tap(HOS_PAD_START) == SWKBD_OK);
    /* the edges, and the last row's wide keys; the stick moves as the D-pad does */
    start("");
    CHECK(look(0) == SWKBD_NOTHING && f.row == 1 && f.col == 0);
    tap(HOS_PAD_LS_LEFT);
    CHECK(f.col == 9);
    tap(HOS_PAD_UP), tap(HOS_PAD_UP);
    CHECK(f.row == 4 && f.col == 9);
    tap(HOS_PAD_RIGHT);
    CHECK(f.col == 0);
    tap(HOS_PAD_RIGHT), tap(HOS_PAD_DOWN);
    CHECK(f.row == 0 && f.col == 2);
    /* held: one step, then the repeats after 0.35 s */
    start("");
    look(0);
    for (int i = 0; i < 20; i++) look(1ULL << HOS_PAD_RIGHT);   /* (0.32 s) */
    CHECK(f.col == 1);
    for (int i = 0; i < 20; i++) look(1ULL << HOS_PAD_RIGHT);
    CHECK(f.col >= 4 && f.col <= 6);
    /* a number pad: digits alone */
    start("");
    f.numeric = 1;
    CHECK(type("a") == SWKBD_REFUSED && type("7") == SWKBD_CHANGED && !swkbd_cell_works(&f, 1, 0) && swkbd_cell_works(&f, 0, 0));
    puts("swkbd field: all cases right");
    return 0;
}
'''

WINDOW = CHECK + r'''
#include <stdint.h>
/* (host/hos.h, whose guest headers only a game build has: what the window takes from it) */
void hos_log(const char *fmt, ...);
int64_t hos_now_ns(void);
int hos_vcore_away(void);
void hos_vcore_back(void);
@WINDOW@
static HWND game;
static uint64_t pads;
void *hos_window_handle(void) { return game; }
uint64_t hos_pads_now(int front, uint64_t before) { (void)front; (void)before; return pads; }
int hos_keyboard_counts(int vk) { (void)vk; return 1; }
int game_binding(int set, int button, int slot) { (void)set; (void)slot; return button == HOS_SW_A ? HOS_PAD_EAST : HOS_PAD_SOUTH; }
static int frames_left_out;
void rx_option_set(int id, int value) { frames_left_out += id == HOS_OPT_BACKGROUND_PAUSED && value; }
int64_t hos_now_ns(void) { return (int64_t)GetTickCount64() * 1000000; }
void hos_log(const char *fmt, ...) { (void)fmt; }
static int cores_away;
int hos_vcore_away(void) { cores_away++; return 1; }
void hos_vcore_back(void) { cores_away--; }

static volatile LONG game_stuck;   /* (the game's window answers no message: its thread is busy closing) */
static DWORD WINAPI game_window(void *up) {
    game = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "STATIC", "", WS_POPUP, -30000, -30000, 1280, 720, NULL, NULL, NULL, NULL);
    ShowWindow(game, SW_SHOWNOACTIVATE);
    SetEvent((HANDLE)up);
    MSG m;
    while (GetMessageA(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_APP) { game_stuck = 1; Sleep(INFINITE); }
        DispatchMessageA(&m);
    }
    return 0;
}
static void (*player)(HWND w);
static DWORD WINAPI player_main(void *arg) {   /* (what the player does once the window is up) */
    (void)arg;
    for (int i = 0; i < 1000 && !(hos_swkbd_open() && kb.w && IsWindowVisible(kb.w)); i++) Sleep(5);
    CHECK(kb.w && !IsWindowEnabled(game));
    player(kb.w);
    return 0;
}
static int run(SwkbdAnswer *a, void (*does)(HWND)) {
    memset(a, 0, sizeof *a);
    a->max_len = 9, a->disabled = 1u << 2 | 1u << 3 | 1u << 5;
    HANDLE t = NULL;
    player = does;
    if (does) t = CreateThread(NULL, 0, player_main, NULL, 0, NULL);
    const int answered = hos_swkbd_window(a);
    if (t) WaitForSingleObject(t, INFINITE), CloseHandle(t);
    CHECK(!hos_swkbd_open() && !cores_away);
    return answered;
}
static int is(const SwkbdAnswer *a, const char *want) {
    char b[SWKBD_MAX_UNITS * 3 + 1];
    swkbd_utf16_to_utf8(a->text, a->len, b, sizeof b);
    return !strcmp(b, want);
}
static void types(HWND w) {
    PostMessageW(w, WM_KEYDOWN, 'W', 0x40000001);   /* (held since before: Link walked with it) */
    for (const char *s = "Ro@ach the 2nd"; *s; s++) PostMessageW(w, WM_CHAR, (WPARAM)*s, 1);
    PostMessageW(w, WM_KEYDOWN, VK_BACK, 1);
    PostMessageW(w, WM_KEYDOWN, VK_RETURN, 0x40000001);   /* (a held Enter confirms nothing) */
    PostMessageW(w, WM_KEYDOWN, VK_BACK, 1);
    PostMessageW(w, WM_KEYDOWN, VK_RETURN, 1);
}
static void escapes(HWND w) { PostMessageW(w, WM_CHAR, 'x', 1); PostMessageW(w, WM_KEYDOWN, VK_ESCAPE, 1); }
static void presses(HWND w) {   /* (the controller: A held from the talk, then Q, W and OK; A is the right button here) */
    (void)w;
    const uint64_t a = 1ULL << HOS_PAD_EAST, steps[] = {0, a, 0, 1ULL << HOS_PAD_RIGHT, 0, a, 0, 1ULL << HOS_PAD_START, 0};
    for (int i = 0; i < 9; i++) Sleep(80), pads = steps[i];
}
static void quits(HWND w) {
    (void)w;
    PostMessageA(game, WM_APP, 0, 0);
    while (!game_stuck) Sleep(1);
    hos_swkbd_close_asked();
}
static void picture(const char *file) {   /* (the window as drawn, for a look at it) */
    SwkbdAnswer a;
    memset(&a, 0, sizeof a);
    a.max_len = 9, a.disabled = 1u << 2 | 1u << 3 | 1u << 5;
    a.len = swkbd_utf8_to_utf16("Epona", a.text, 9);
    swkbd_field_start(&kb.f, &a);
    layout(1920, 1080);
    kb.font = font_of(kb.cell * 9 / 20), kb.big = font_of(kb.cell * 7 / 10);
    BITMAPINFOHEADER h = {sizeof h, kb.width, -kb.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void *bits;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP b = CreateDIBSection(dc, (BITMAPINFO *)&h, DIB_RGB_COLORS, &bits, NULL, 0);
    SelectObject(dc, b);
    draw(dc);
    GdiFlush();
    const DWORD size = (DWORD)(kb.width * kb.height * 4);
    BITMAPFILEHEADER fh = {0x4d42, (DWORD)(sizeof fh + sizeof h) + size, 0, 0, sizeof fh + sizeof h};
    FILE *f = fopen(file, "wb");
    CHECK(f);
    fwrite(&fh, sizeof fh, 1, f), fwrite(&h, sizeof h, 1, f), fwrite(bits, size, 1, f);
    fclose(f);
}
int main(int argc, char **argv) {
    if (argc > 1) return picture(argv[1]), 0;
    HANDLE up = CreateEventA(NULL, FALSE, FALSE, NULL);
    CreateThread(NULL, 0, game_window, up, 0, NULL);
    WaitForSingleObject(up, INFINITE);
    CHECK(game);
    SwkbdAnswer a;
    CHECK(run(&a, types) && a.confirmed && is(&a, "Roach t") && frames_left_out == 1);
    CHECK(IsWindowEnabled(game));
    pads = 1ULL << HOS_PAD_EAST;
    CHECK(run(&a, presses) && a.confirmed && is(&a, "Qw"));
    CHECK(run(&a, escapes) && !a.confirmed && !a.len && IsWindowEnabled(game));
    _putenv("HOS_SWKBD_WINDOW=0");
    CHECK(!run(&a, NULL));
    _putenv("HOS_SWKBD_WINDOW=");
    _putenv("HOS_HEADLESS=1");
    CHECK(!run(&a, NULL));
    _putenv("HOS_HEADLESS=");
    _putenv("HOS_INPUT_PLAY=a.rec");
    CHECK(!run(&a, NULL));
    _putenv("HOS_INPUT_PLAY=");
    CHECK(run(&a, quits) && !a.confirmed);
    CHECK(!run(&a, NULL));   /* (the game is closing: never again) */
    puts("swkbd window: all cases right");
    return 0;
}
'''


def text(*parts):
    return ROOT.joinpath(*parts).read_text(encoding="utf-8")


def before(source, name, first, then):
    a, b = source.find(first), source.find(then)
    if a < 0 or b < 0 or a > b:
        raise SystemExit("%s: %r is not before %r" % (name, first, then))


def wiring():
    call = text("host", "nn_swkbd.c")
    before(call, "nn_swkbd.c", "if (!(forced && *forced))", "hos_swkbd_window(&typed)")
    backend = text("host", "rx_backend.c")
    before(backend[backend.index("void rx_close_asked(void) {"):], "rx_backend.c", "hos_swkbd_close_asked();",
           '"mkwvk_close_asked"')
    if "|| hos_swkbd_open()" not in text("host", "game_settings.h"):
        raise SystemExit("game_settings.h: the game gets the input typed into the text entry window")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="cc")
    parser.add_argument("--picture", help="write the window as drawn to this .bmp and stop (Windows)")
    args = parser.parse_args()
    wiring()
    with tempfile.TemporaryDirectory(prefix="swkbd-field-") as tmp:
        def built(name, source, *libs):
            c, exe = Path(tmp) / (name + ".c"), Path(tmp) / (name + ".exe")
            c.write_text(source, encoding="utf-8")
            subprocess.run([args.cc, "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            "-I" + str(ROOT / "host"), str(c), "-o", str(exe), *libs], check=True)
            return str(exe)
        if not args.picture:
            subprocess.run([built("field", FIELD)], check=True)
        if os.name == "nt":
            env = {k: v for k, v in os.environ.items() if not k.startswith("HOS_")}
            window = text("host", "swkbd_window.c").replace('#include "hos.h"\n', "", 1)
            exe = built("window", WINDOW.replace("@WINDOW@", window), "-lgdi32", "-luser32")
            subprocess.run([exe] + ([os.path.abspath(args.picture)] if args.picture else []), check=True, timeout=60, env=env)


if __name__ == "__main__":
    main()
