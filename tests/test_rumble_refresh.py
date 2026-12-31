"""A held rumble is sent again before SDL's one-second effect ends, including to a controller that just opened.

SDL_GameControllerRumble stops when its duration ends. The poll used to call it only when the strength
changed, and it remembered that change even when no controller was open yet.

Run with: python -I -B tests/test_rumble_refresh.py
"""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


SOURCE = Path(__file__).resolve().parents[1] / "host" / "pad_sdl.c"
HALF = 500000000


def function(name):
    text = SOURCE.read_text(encoding="utf-8")
    at = text.index(name)
    start = text.index("{", at)
    depth = 0
    for i in range(start, len(text)):
        depth += text[i] == "{"
        depth -= text[i] == "}"
        if depth == 0:
            return text[at:i + 1]
    raise RuntimeError("no end for " + name)


class RumbleRefreshTests(unittest.TestCase):
    def test_each_controller_is_sent_its_own_rumble(self):
        poll = function("static void pads_poll")
        self.assertIn("rumble_due(", poll)
        self.assertNotIn("last_lo", poll)
        self.assertIn("pads[i].rumble_ns = now", poll)

    def test_a_flydigi_pads_rumble_is_spaced(self):
        """Issue 38: a rumble changed each 4 ms poll kept a Flydigi pad from sending its gyroscope and sticks. At most one each
        50 ms, the strongest of those between, and the last one asked for in the end."""
        poll = function("static void pads_poll")
        self.assertLess(poll.index("rumble_spaced(pads[i].vendor"), poll.index("if (rumble_due("))
        fixture = r"""
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %%d %%s\n", __LINE__, #x); return 1; } } while (0)
#define RUMBLE_SPACE_NS 50000000LL
%s
%s
static int64_t sent_ns; static uint16_t sent[2], top[2]; static int sends, strongest;
/* the poll's rule */
static void step(unsigned vendor, int64_t now, uint16_t lo, uint16_t hi) {
    uint16_t m[2] = {lo, hi};
    if (!rumble_spaced(vendor, m, top, now, sent_ns)) return;
    if (!rumble_due(m[0], m[1], sent[0], sent[1], now, sent_ns)) return;
    memcpy(sent, m, sizeof m), sent_ns = now, sends++;
    if (m[0] > strongest) strongest = m[0];
}
int main(void) {
    const int64_t ms = 1000000, t = 1000000 * ms;
    for (int k = 0; k < 2; k++) {
        const unsigned vendor = k ? 0x04b4 : 0x37d7;
        sent_ns = sends = strongest = 0, memset(sent, 0, sizeof sent), memset(top, 0, sizeof top);
        step(vendor, t, 1000, 0);
        CHECK(sends == 1 && sent[0] == 1000);                       /* the first at once */
        for (int i = 1; i < 250; i++) step(vendor, t + i * 4 * ms, (uint16_t)(1000 + i %% 7 * 100), 0);
        CHECK(sends >= 15 && sends <= 20);                          /* a second of changes: 20 at most */
        CHECK(strongest == 1600);
        sends = 0;
        step(vendor, t + 2000 * ms, 0, 0);
        CHECK(sends == 1);
        step(vendor, t + 2004 * ms, 0, 40000);                      /* a knock shorter than the wait */
        for (int i = 2; i < 40; i++) {
            step(vendor, t + 2000 * ms + i * 4 * ms, 0, 0);
            if (sends == 2) CHECK(sent[1] == 40000);
        }
        CHECK(sends == 3 && !sent[0] && !sent[1]);                  /* felt, then silence */
    }
    sent_ns = sends = 0, memset(sent, 0, sizeof sent), memset(top, 0, sizeof top);
    for (int i = 0; i < 250; i++) step(0x054c, t + i * 4 * ms, (uint16_t)(1000 + i), 0);
    CHECK(sends == 250 && !top[0]);                                 /* any other pad: every change, as before */
    return 0;
}
""" % (function("static int rumble_spaced"), function("static int rumble_due"))
        self.run_c(fixture)

    def test_a_held_rumble_is_sent_again_before_it_lapses(self):
        src = function("static int rumble_due")
        self.assertIn("500000000LL", src)
        fixture = r"""
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %%d %%s\n", __LINE__, #x); return 1; } } while (0)
%s
int main(void) {
    CHECK(rumble_due(1000, 0, 0, 0, 1000, 0) == 1);                 /* a controller that has not been sent this yet */
    CHECK(rumble_due(1000, 0, 1000, 0, 1000, 1000) == 0);           /* the same strength, just sent */
    CHECK(rumble_due(1000, 0, 1000, 0, 1000 + %dLL - 1, 1000) == 0);
    CHECK(rumble_due(1000, 0, 1000, 0, 1000 + %dLL, 1000) == 1);    /* still wanted, and the effect would be ending */
    CHECK(rumble_due(0, 0, 0, 0, 1000 + %dLL, 1000) == 0);          /* silence is not sent again */
    CHECK(rumble_due(0, 0, 1000, 200, 1000, 0) == 1);               /* a stop */
    return 0;
}
""" % (src, HALF, HALF, HALF)
        self.run_c(fixture)

    def run_c(self, fixture):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "rumble.c")
            with open(path, "w", encoding="utf-8") as f:
                f.write(fixture)
            exe = os.path.join(d, "rumble")
            cc = os.environ.get("CC", "cc")
            made = subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", path, "-o", exe],
                                  capture_output=True, text=True)
            self.assertEqual(made.returncode, 0, made.stderr)
            ran = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual(ran.returncode, 0, ran.stderr)


if __name__ == "__main__":
    unittest.main()
