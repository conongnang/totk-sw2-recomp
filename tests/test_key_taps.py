"""A key pressed and let go between two of the game's input reads counts once (host/key_taps.h), at any frame rate.

A key's real times (down, up, its message handled by the window's thread, late or not) are played against reads at a frame
rate, two reads a frame, and the presses the game sees are counted: one for each press, never two, a held key as long as
it is held, two quick taps as two, none for a tap older than the limit. GetAsyncKeyState alone (the reads before the fix)
is run beside it and must miss the taps this is for.

Run with python -I -B tests/test_key_taps.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

CODE = r'''
#include <stdio.h>
#include <stdlib.h>
#include "KEY_TAPS_H"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); exit(1); } } while (0)
typedef struct { int down, up, told; } Press;   /* ms from the start: the key's down and up, its message handled */

/* The presses the game counts (up to down between two reads), and the frames it saw the key down */
static int play(const Press *p, int n, int fps, int phase, int end, int taps, int *frames) {
    KeyTap k = {0};
    const uint32_t t0 = 0xfffffff0u;   /* (the clock wraps on the way) */
    int told = 0, was = 0, count = 0;
    *frames = 0;
    for (int f = 0; phase + f * 1000 / fps < end; f++) {
        for (int r = 0; r < 2; r++) {   /* (a second reader 1 ms on) */
            const int now = phase + f * 1000 / fps + r;
            for (; told < n && p[told].told <= now; told++) key_tap_note(&k, t0 + (uint32_t)p[told].down);
            int down = 0;
            for (int i = 0; i < n; i++) down |= now >= p[i].down && now < p[i].up;
            const int got = taps ? key_tap_read(&k, down, 1, t0 + (uint32_t)now, f) : down;
            CHECK(!down || got);   /* (a key that is down is never taken from the game) */
            count += got && !was;
            *frames += got && !r;
            was = got;
        }
    }
    CHECK(!was);
    return count;
}

int main(void) {
    static const int rates[] = {10, 20, 30, 45, 60, 120, 240};
    int frames, missed = 0;
    for (unsigned r = 0; r < sizeof rates / sizeof *rates; r++) {
        const int fps = rates[r];
        for (int phase = 0; phase < 1000 / fps + 1; phase++)
            for (int at = 300; at < 420; at += 3)
                for (int late = 0; late <= 40; late += 8) {   /* (the window's thread late with the message) */
                    static const int holds[] = {2, 15, 40, 90, 400};
                    for (unsigned h = 0; h < sizeof holds / sizeof *holds; h++) {
                        const Press one = {at, at + holds[h], at + late};
                        const int got = play(&one, 1, fps, phase, 1200, 1, &frames);
                        if (got != 1) fprintf(stderr, "%d fps, phase %d, down at %d for %d ms, told %d late: %d presses\n", fps, phase, at, holds[h], late, got);
                        CHECK(got == 1);
                        CHECK(frames <= holds[h] * fps / 1000 + 1 + KEY_TAP_FRAMES);
                        missed += !play(&one, 1, fps, phase, 1200, 0, &frames);
                    }
                }
    }
    CHECK(missed);   /* (the reads alone lose taps: what this is for) */
    /* two taps 200 ms apart, at 20 fps and more: two presses */
    for (unsigned r = 1; r < sizeof rates / sizeof *rates; r++)
        for (int phase = 0; phase < 1000 / rates[r] + 1; phase++) {
            const Press two[2] = {{300, 310, 300}, {500, 510, 500}};
            CHECK(play(two, 2, rates[r], phase, 1200, 1, &frames) == 2);
        }
    /* nothing from a tap the reads come back to too late, nor from one the keyboard did not count for */
    KeyTap k = {0};
    key_tap_note(&k, 1000);
    CHECK(!key_tap_read(&k, 0, 1, 1000 + KEY_TAP_MAX_MS + 1, 5) && !k.pressed);
    key_tap_note(&k, 2000);
    CHECK(!key_tap_read(&k, 0, 0, 2001, 6) && !key_tap_read(&k, 0, 1, 2002, 7));
    /* (no presents: a tap ends by its time) */
    key_tap_note(&k, 3000);
    CHECK(key_tap_read(&k, 0, 1, 3010, 20) && key_tap_read(&k, 0, 1, 3200, 20) && !key_tap_read(&k, 0, 1, 3300, 20));
    puts("PASS: a key tapped between two reads counts once");
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="key-taps-") as tmp:
        source, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
        source.write_text(CODE.replace("KEY_TAPS_H", (ROOT / "host/key_taps.h").as_posix()), encoding="utf-8")
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
