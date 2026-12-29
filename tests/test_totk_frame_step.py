"""TotK's real-time frame step (host/totk_frame.c) and its pacing (host/nn_vi.c), with no game.

The step written to frame.vsyncs (the value the site table's totk.frameStep and totk.globalRatio rules multiply by)
must be the mean of the last five present intervals in 60 Hz vsyncs, at least 1/240 s and at most 1/15 s a frame,
kept through a gap (a load) and 0 (the game's own step) with Game speed Per frame at the cap of 60, times the held
fast-forward's speed (1/15 s at most) and back to the frame's own time once it is let go, and nothing at all
in a build whose tables do not place the sites. With the step on, nn_vi.c's whole_vsync_game lets the frame rate cap
apply to TotK, at most 240; with it off, TotK stays at 60. The equipment-switch cooldown's floor (totk.cooldownFloor) is
scaled to 0 by the least float while the step is on, and the fades' least increment (totk.fadeFloor) is 1.

Run with python -I -B tests/test_totk_frame_step.py [--cc clang].
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import between  # noqa: E402
from area_settings import HOS_SETTING_C  # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef void Ctx;
static int totk = 1, placed = 1, chosen, per_frame, speed = 100;
static const char *realtime_env, *fps_env;
static int64_t clock_ns = 1000000000LL;
int64_t hos_now_ns(void) { return clock_ns; }
static char *fake_getenv(const char *name) {
    if (!strcmp(name, "HOS_TOTK_REALTIME")) return (char *)realtime_env;
    if (!strcmp(name, "HOS_FPS_MAX")) return (char *)fps_env;
    return NULL;
}
#define getenv fake_getenv
#include "ENV_ON_H"
static void hos_log(const char *format, ...) { (void)format; }
int hos_game_is_totk(void) { return totk; }
int game_site_placed(const char *name) {
    return placed && (!strcmp(name, "totk.frameStep") || !strcmp(name, "totk.globalRatio") ||
                      !strcmp(name, "totk.cooldownFloor"));
}
int64_t game_movie_seen_ns(void) { return 0; }
int hos_fast_forward(void) { return 0; }
void totk_peek_log(void) {}
/* (fix/shadowq: host/totk_quality.c, read at each present; the lightning chances' scale follows the step) */
static int quality_reads;
static float lightning_seen = -1.0f;
static void hos_totk_shortage_presented(int64_t now) { (void)now; }   /* (host/totk_shortage.c: a diagnostic) */
static const void *hos_totk_quality(void) { quality_reads++; return NULL; }
static void hos_totk_lightning_step(float vsyncs) { lightning_seen = vsyncs; }
/* (fps_refresh's menu pacing at the display's refresh: no menu up and no load here, so the cap alone sets the rate) */
int game_loading(void) { return 0; }
int game_menu_up(void) { return 0; }
int rx_menu_open(void) { return 0; }
int rx_display_refresh_mhz(void) { return 0; }
int hos_display_exact_mhz(void) { return 0; }
int setting_value(const char *field, int other) {
    return !strcmp(field, "frame_rate_cap") ? chosen : !strcmp(field, "game_speed") ? !per_frame : other;
}
HOS_SETTING_H
STEP
SELECTION
static float vsyncs(void) { float f; uint32_t b = hos_frame_vsyncs_bits; memcpy(&f, &b, 4); return f; }
static void present_every(int64_t ns, int n, int cap) {
    for (int i = 0; i < n; i++) { clock_ns += ns; hos_totk_frame_presented(clock_ns, cap, per_frame, speed); }
}
static int near(float a, double b) { return fabs(a - b) < 1e-4; }
int main(int argc, char **argv) {
    const char *what = argv[1];
    if (argc > 2) realtime_env = argv[2];
    if (!strcmp(what, "unplaced") || !strcmp(what, "oot")) {
        placed = !strcmp(what, "oot"), totk = !placed;
        present_every(8333333, 20, 120);
        assert(hos_frame_vsyncs_bits == 0 && !hos_totk_realtime() && hos_totk_cooldown_floor_bits == 0 && hos_totk_fade_floor == 0);
        assert(lightning_seen < 0 && quality_reads > 0);   /* (fix/shadowq: the settings read, no lightning step) */
        chosen = 2;   /* (the cap row's 120) */
        fps_refresh();
        assert(fps_max() == (totk ? 60 : 120));   /* (TotK without its step: whole vsyncs, 60) */
        return 0;
    }
    if (!strcmp(what, "off")) {   /* (HOS_TOTK_REALTIME=0) */
        present_every(8333333, 20, 120);
        assert(hos_frame_vsyncs_bits == 0 && !hos_totk_realtime() && hos_totk_cooldown_floor_bits == 0 && hos_totk_fade_floor == 0);
        chosen = 2; fps_refresh(); assert(fps_max() == 60);
        return 0;
    }
    assert(hos_totk_realtime());
    /* (the cooldown's floor scaled to 0 by the least float, bits 1, with the step) */
    assert(hos_totk_cooldown_floor_bits == 1);
    assert(hos_totk_fade_floor == 1);   /* (the fades' increment at least 1: fix/realtime2) */
    { float least, eps = 1.1920929e-7f; uint32_t one = 1; memcpy(&least, &one, 4); assert(eps * least == 0.0f); }
    /* (the cap applies, 240 at most: uncapped and HOS_FPS_MAX=1000 are 240 for TotK) */
    chosen = 2; fps_refresh(); assert(fps_max() == 120);
    chosen = 6; fps_refresh(); assert(fps_max() == 240);
    chosen = -1; fps_refresh(); assert(fps_max() == 30);
    /* (the display's own rate near the cap, but no frame under TotK's 1/240 s) */
    assert(refresh_locked_period(240, 239760, 0) == 1000000000000LL / 239760);
    assert(refresh_locked_period(120, 239760, 0) == 2000000000000LL / 239760);
    assert(refresh_locked_period(240, 240400, 0) == 0);
    /* (issue #13: a rate the game holds, 2 vsyncs for a memory's movie: 30 fps under any cap above it and any menu's
       refresh, a step of 2 vsyncs with it; not held, or under a slower cap, the period stays) */
    {
        const int caps[] = {60, 90, 120, 144, 240};
        for (int i = 0; i < 5; i++) {
            assert(held_period(1000000000LL / caps[i], 2) == 2 * (1000000000LL / 60));
            assert(held_period(1000000000LL / caps[i], 0) == 1000000000LL / caps[i]);
        }
        assert(held_period(1000000000LL / 45, 2) == 2 * (1000000000LL / 60));
        assert(held_period(50000000LL, 2) == 50000000LL);
        present_every(held_period(1000000000LL / 144, 2), 7, 144);
        assert(near(vsyncs(), 2.0));
        hos_frame_vsyncs_bits = 0;
        present_every(500000000, 1, 60);   /* (a gap: the mean starts again) */
    }
    /* (the first present after a gap gives nothing: the game's own step) */
    present_every(500000000, 1, 60);
    assert(hos_frame_vsyncs_bits == 0);
    /* (60 fps: one vsync a frame; 120 fps: half, once five 120 fps frames fill the mean) */
    present_every(16666667, 5, 60);
    assert(near(vsyncs(), 1.0));
    present_every(8333333, 2, 120);
    assert(vsyncs() > 0.5f && vsyncs() < 1.0f);
    present_every(8333333, 5, 120);
    assert(near(vsyncs(), 0.5));
    assert(near(lightning_seen, 0.5) && quality_reads > 0);   /* (fix/shadowq: the lightning scale told each step) */
    /* (faster than 240: held at 1/240 s; slower than 15: held at 1/15 s) */
    present_every(2000000, 5, 240);
    assert(near(vsyncs(), 0.25));
    present_every(100000000, 5, 60);
    assert(near(vsyncs(), 4.0));
    /* (fix/realtime2: frames faster than 240 a second for a while, slower after: the floor's extra time is taken back,
       so the game time stepped stays the wall time) */
    {
        double game = 0, wall = 0;
        for (int i = 0; i < 410; i++) {   /* (the first 10 fill the mean with this pattern: not counted) */
            const int64_t ns = (i / 5) % 2 ? 6000000 : 3000000;
            clock_ns += ns;
            hos_totk_frame_presented(clock_ns, 240, per_frame, speed);
            if (i < 10) continue;
            wall += ns * 1e-9, game += vsyncs() / 60.0;
            assert(vsyncs() >= 0.25f - 1e-6f);
        }
        if (!(fabs(game - wall) / wall < 0.01)) printf("game %f wall %f\n", game, wall), fflush(stdout);
        assert(fabs(game - wall) / wall < 0.01);
    }
    /* (a gap of a load keeps the last step, then the mean starts again from the new frames) */
    present_every(16666667, 5, 60);
    assert(near(vsyncs(), 1.0));
    present_every(500000000, 1, 60);
    assert(near(vsyncs(), 1.0));
    present_every(11111111, 1, 90);
    assert(near(vsyncs(), 2.0 / 3.0));
    /* (Game speed Per frame at the cap of 60: the game's own step; above 60 still real time) */
    per_frame = 1;
    present_every(16666667, 3, 60);
    assert(hos_frame_vsyncs_bits == 0);
    present_every(8333333, 6, 120);
    assert(near(vsyncs(), 0.5));
    /* (Fast-forward held: the frame's time times the speed at any cap, 1/15 s at most, and the frame's own time again at
       the first present after it is let go) */
    per_frame = 0;
    {
        const struct { int cap, speed; double held; } rows[] = {
            {60, 200, 2.0}, {60, 400, 4.0}, {120, 200, 1.0}, {240, 150, 0.375}, {144, 400, 60.0 / 144 * 4}, {30, 200, 4.0}, {30, 400, 4.0},
        };
        for (unsigned i = 0; i < sizeof rows / sizeof *rows; i++) {
            const int64_t ns = 1000000000LL / rows[i].cap;
            speed = 100, present_every(ns, 12, rows[i].cap);
            assert(near(vsyncs(), 60.0 / rows[i].cap));
            speed = rows[i].speed, present_every(ns, 1, rows[i].cap);
            assert(near(vsyncs(), rows[i].held));
            present_every(ns, 9, rows[i].cap);
            assert(near(vsyncs(), rows[i].held));
            speed = 100, present_every(ns, 1, rows[i].cap);
            assert(near(vsyncs(), 60.0 / rows[i].cap));
        }
        /* (let go in a load, whose frames give no sample) */
        speed = 200, present_every(16666667, 6, 60);
        assert(near(vsyncs(), 2.0));
        speed = 100, present_every(500000000, 1, 60);
        assert(near(vsyncs(), 1.0));
    }
    /* (Per frame at the cap of 60: the measured step while held, the game's own once let go) */
    per_frame = 1;
    present_every(16666667, 3, 60);
    assert(hos_frame_vsyncs_bits == 0);
    speed = 300, present_every(16666667, 3, 60);
    assert(near(vsyncs(), 3.0));
    speed = 100, present_every(16666667, 1, 60);
    assert(hos_frame_vsyncs_bits == 0);
    return 0;
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default="clang")
    args = parser.parse_args()
    step_src = (ROOT / "host/totk_frame.c").read_text(encoding="utf-8")
    vi = (ROOT / "host/nn_vi.c").read_text(encoding="utf-8")
    step = between(step_src, "volatile uint32_t hos_frame_vsyncs_bits", "/* (the site totk.bounceTest")
    selection = between(vi, "enum { FPS_UNCAPPED", "static int64_t next_frame_at")
    fixture = (FIXTURE.replace("ENV_ON_H", (ROOT / "gpu/vk/compat/longshot_env.h").as_posix())
               .replace("HOS_SETTING_H", HOS_SETTING_C).replace("STEP", step).replace("SELECTION", selection))
    with tempfile.TemporaryDirectory(prefix="totk-step-") as tmp:
        source = Path(tmp) / "fixture.c"
        exe = Path(tmp) / "fixture.exe"
        source.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cc, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                        str(source), "-o", str(exe)], check=True)
        for case in (["on"], ["on", "1"], ["off", "0"], ["unplaced"], ["oot"]):
            subprocess.run([str(exe), *case], check=True)
    print("PASS: TotK's frame step and its pacing")


if __name__ == "__main__":
    main()
