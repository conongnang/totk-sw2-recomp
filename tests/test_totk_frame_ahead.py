"""TotK a frame ahead of the GPU, RX_VK_TOTK_FRAME_AHEAD (no game/GPU required): the game's one wait a frame for the frame it
presented last ends once the frame before that one is done, and only where nothing can go wrong for it; every other case
waits as before (-1). frame_ahead_can, frame_ahead_on and frame_ahead_wait are cut from gpu/vk/vk_replay.cpp, the host's
question (totk_frame_ahead) from host/nvn_native.c, and compiled with stand-ins for the replay's state; one process a device
case, as the renderer decides once whether it can.

Each case checks one rule: off by default, and off with no render thread, no VRAM mirrors or no timeline of the recordings;
on, the wait is for the present before the newest, never for less; a value older than that present or newer than the newest one
waits as before; the asked frame's jobs are recorded first; guest memory read in place by a part still on the GPU, or read so
lately while a submission is stopped, waits as before; a poll is answered 0 until all of it holds, a wait out of time waits as
before. The host asks for TotK's build at that one call, with a timeout, for a sync a queue has fenced; nvnSyncWait asks it before
its own wait, and enqueue notes the presents' values.

python -I -B tests/test_totk_frame_ahead.py [--cxx clang++]
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import between, block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r"""
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
static bool env1(const char* n) { const char* e = getenv(n); return e && *e == '1'; }
static int env_on_or(const char* n, int d) { const char* e = getenv(n); return e ? *e == '1' : d; }
static void logf(const char* f, ...) { va_list a; va_start(a, f); printf("log: "); vprintf(f, a); printf("\n"); va_end(a); }
static struct Host { int (*ab_value)(const char*, int) = nullptr; } host_one, *host = &host_one;
static bool async_on() { return env1("ASYNC"); }
static bool memory_mirrors_on() { return env1("MIRRORS"); }
static void* rec_timeline = env1("TIMELINE") ? &host_one : nullptr;
static bool per_queue_fences_off() { return false; }
enum { FR_WAIT = 1 };
static void gate_need_value(uint64_t) {}
static uint64_t queue_flush_for(int, uint64_t) { return 0; }
static std::mutex q_mu;
static std::condition_variable q_idle;
static std::deque<std::pair<uint64_t, uint64_t>> handed_values;
static uint64_t handed_presents[2] = {}, q_done = 0;
template <class Cv, class P>
static bool rt_held_wait_until(std::unique_lock<std::mutex>& lk, Cv& cv, std::chrono::steady_clock::time_point end, P done) {
    return cv.wait_until(lk, end, done);
}
static std::atomic<int> blocked_n{0};
static uint64_t in_place = 0;                 // (the newest part that read guest memory in place)
static uint64_t memory_in_place_part() { return in_place; }
static uint64_t part_known = ~0ull;           // (parts up to it are submitted: vk_part_seq has their recording)
static uint64_t vk_part_seq(uint64_t part) { return part <= part_known ? part * 10 : 0; }
static std::atomic<uint64_t> gpu_parts{0};    // (recordings done)
static uint64_t vk_parts_reached() { return gpu_parts.load(); }
static std::atomic<uint64_t> gpu_done{0};     // (values done)
static uint64_t asked = 0;                    // (the value the GPU was waited for)
static int wait(uint64_t f, uint64_t timeout_ns) {
    asked = f;
    const auto end = std::chrono::steady_clock::now() + std::chrono::nanoseconds(timeout_ns);
    while (gpu_done.load() < f) {
        if (!timeout_ns || std::chrono::steady_clock::now() >= end) return 0;
        std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    return 1;
}
/* RULE */
// (the host's side)
struct nvn_sync { uint32_t magic; int fenced; uint64_t fence; };
static bool totk = true;
static int hos_game_is_totk() { return totk; }
static int answer = 1, questions = 0;
static int rx_nvn_skip_tail_wait(uint64_t, uint64_t) { return questions++, answer; }
/* HOST */
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL: %s (line %d)\n", what, __LINE__); fails++; } else printf("ok: %s\n", what); } while (0)
static const uint64_t kLong = 2000000000ull, kShort = 3000000ull;   // (2 s; 3 ms)
// (frames of three values: submits 1 and 2, present 3; submits 4 and 5, present 6; 7 and 8, 9. A job's number is its value + 100)
static void frames() {
    handed_values.clear();
    for (uint64_t v = 1; v <= 9; v++) handed_values.emplace_back(v, v + 100);
    handed_presents[0] = 9, handed_presents[1] = 6;
    q_done = 109, gpu_done = 6, blocked_n = 0, in_place = 0, asked = 0;
}
int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode != "on" && mode != "ab") {
        frames();
        gpu_done = 100;
        CHECK(frame_ahead_wait(8, 0) == -1 && frame_ahead_wait(8, kShort) == -1 && !asked, "TotK's frame wait as before");
        return fails ? 1 : 0;
    }
    if (mode == "ab") {
        static int side = 0;
        host->ab_value = [](const char*, int normal) { return side ? 1 : normal; };
        frames();
        CHECK(frame_ahead_wait(8, kShort) == -1, "HOS_AB's normal side: as before");
        side = 1;
        CHECK(frame_ahead_wait(8, kShort) == 1, "HOS_AB's other side: a frame ahead");
        return fails ? 1 : 0;
    }
    frames();
    CHECK(frame_ahead_wait(8, 0) == 1 && asked == 6, "the frame before done: the frame presented last counts as done");
    CHECK(frame_ahead_wait(9, 0) == 1 && asked == 6, "a fence taken after the present too");
    gpu_done = 5;
    CHECK(frame_ahead_wait(8, 0) == 0, "the frame before not done: a poll is not yet (0)");
    CHECK(frame_ahead_wait(8, kShort) == -1, "and a wait out of time is as before (-1)");
    frames(), asked = 0;
    CHECK(frame_ahead_wait(6, kShort) == -1 && frame_ahead_wait(5, kShort) == -1 && !asked, "a value of the frame before: as before (-1)");
    CHECK(frame_ahead_wait(10, kShort) == -1 && !asked, "a value past the newest present: as before (-1)");
    handed_presents[1] = 0;
    CHECK(frame_ahead_wait(8, kShort) == -1, "the first present: as before (-1)");
    // the asked frame's jobs recorded first, up to its value and no further
    frames(), q_done = 107;
    CHECK(frame_ahead_wait(8, 0) == 0, "the asked value's job not run: a poll is not yet (0)");
    CHECK(frame_ahead_wait(8, kShort) == -1, "and a wait out of time is as before (-1)");
    q_done = 108;
    CHECK(frame_ahead_wait(8, kLong) == 1, "its job run, the present after it not: the frame counts as done");
    // guest memory read in place
    frames(), in_place = 12, gpu_parts = 119;
    CHECK(frame_ahead_wait(8, kLong) == -1, "a part that read guest memory in place still on the GPU: as before (-1)");
    part_known = 11, gpu_parts = 1000;
    CHECK(frame_ahead_wait(8, kLong) == -1, "that part not submitted yet: as before (-1)");
    part_known = ~0ull, blocked_n = 1;
    CHECK(frame_ahead_wait(8, kLong) == -1, "a stopped submission after such a part: as before (-1)");
    blocked_n = 0;
    CHECK(frame_ahead_wait(8, kLong) == 1, "that part done: the frame counts as done");
    part_known = 11, gpu_parts = 0, blocked_n = 1;
    CHECK(frame_ahead_wait(8, kLong) == 1, "known done, it is not asked for again, and no read in place since: a stopped submission is no matter");
    // the host's question
    nvn_sync s = {0, 1, 8};
    CHECK(totk_frame_ahead(0x806ce08c, &s, ~0ull) == 1 && questions == 1, "TotK's frame wait asks the renderer");
    answer = -1;
    CHECK(!totk_frame_ahead(0x806ce08c, &s, ~0ull), "the renderer's -1: the wait as before");
    answer = 1, questions = 0;
    CHECK(!totk_frame_ahead(0x806ce058, &s, ~0ull) && !totk_frame_ahead(0x806ce08c, &s, 0), "another call, or a poll: not asked");
    s.fenced = 3;
    CHECK(!totk_frame_ahead(0x806ce08c, &s, ~0ull), "a sync no queue fenced: not asked");
    s.fenced = 1, totk = false;
    CHECK(!totk_frame_ahead(0x806ce08c, &s, ~0ull) && !questions, "another game: not asked");
    printf("%s\n", fails ? "FAILED" : "all cases hold");
    return fails ? 1 : 0;
}
"""


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="clang++")
    a = p.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    native = (ROOT / "host/nvn_native.c").read_text(encoding="utf-8")
    enqueue = block(replay, "void enqueue(Job&& j) {")
    if not enqueue.index("j.value = ++q_values;") < enqueue.index("handed_presents[1] = handed_presents[0], handed_presents[0] = j.value;"):
        raise SystemExit("FAIL: enqueue no longer notes a present's value once it has one")
    sync = block(native, "NV(nvnSyncWait) {")
    if "const int ok = totk_frame_ahead(c->x[30], s, U64(1)) || rx_nvn_wait(" not in sync:
        raise SystemExit("FAIL: nvnSyncWait no longer asks totk_frame_ahead before its own wait")
    rule = "\n".join(block(replay, head) for head in ("bool frame_ahead_can() {", "bool frame_ahead_on() {",
                                                       "int frame_ahead_wait(uint64_t f, uint64_t timeout_ns) {"))
    site = between(native, "#define TOTK_FRAME_WAIT_LR", "/* never fenced: times out")
    src = FIXTURE.replace("/* RULE */", rule).replace("/* HOST */", site)
    keys = ("ASYNC", "MIRRORS", "TIMELINE", "RX_VK_TOTK_FRAME_AHEAD")
    base = {k: v for k, v in os.environ.items() if k not in keys}
    full = dict(ASYNC="1", MIRRORS="1", TIMELINE="1")
    on = dict(full, RX_VK_TOTK_FRAME_AHEAD="1")
    runs = (("on", on), ("ab", full), ("default", full), ("no-render-thread", dict(on, ASYNC="0")),
            ("no-mirrors", dict(on, MIRRORS="0")), ("no-timeline", dict(on, TIMELINE="0")))
    with tempfile.TemporaryDirectory(prefix="totk-ahead-") as tmp:
        tmp = Path(tmp)
        c, exe = tmp / "ahead.cpp", tmp / ("ahead.exe" if os.name == "nt" else "ahead")
        c.write_text(src, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-pthread", str(c),
                        "-o", str(exe)], check=True)
        for mode, env in runs:
            print("--", mode)
            r = subprocess.run([str(exe), mode], capture_output=True, text=True, timeout=120, env=dict(base, **env))
            print(r.stdout, end="")
            if r.returncode:
                raise SystemExit("FAIL: %s\n%s" % (mode, r.stderr))
    print("PASS: TotK's frame wait ends a frame ahead only with the switch on and where nothing the GPU still reads can change")


if __name__ == "__main__":
    main()
