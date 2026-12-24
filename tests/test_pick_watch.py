"""TotK NS2E, issue #18: the log lines on Ultrahand's candidate list (gpu/vk/pick_watch.h; no game or GPU needed).

The rules alone: which reads take a list in, what is told of each (the first, the first with an object, a count every kEvery),
and the counts. Then vk_replay.cpp's own invalidate_quick tail and pick_watch_read, cut from the source, on a made-up guest
memory: a log of a session that reads only zeros says so, and one with an object names it. And that vk_draw.cpp notes the
buffers for TotK's build alone and that both ways out of a CPU read are watched.

python -I -B tests/test_pick_watch.py [--cxx g++]
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r"""
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "pick_watch.h"
static int failures;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
static std::vector<std::string> lines;
static void logf(const char* f, ...) {
    char b[600];
    va_list a;
    va_start(a, f), std::vsnprintf(b, sizeof b, f, a), va_end(a);
    lines.push_back(b);
}
static unsigned char memory[0x1000];
static bool written;
static bool read_guest(uint64_t gpu, void* to, uint64_t n) { return std::memcpy(to, memory + (gpu - 0x10000), n), true; }
static uint64_t guest_of(uint64_t gpu) { return gpu; }
struct Host {
    bool (*gpu_read)(uint64_t, void*, uint64_t);
    uint64_t (*gpu_guest)(uint64_t);
} host_{read_guest, guest_of}, *host = &host_;
static bool memory_writeback_ever(uint64_t, uint64_t) { return written; }
static long long presents_now = 77;
@CUT@
static bool has(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
int main() {
    using namespace pick_watch;
    pick_watch_read(0x10000, 64);
    check(lines.empty() && !watch().buffer_in(0x10000, 64), "the program never drawn: nothing is watched");
    check(watch().note_buffer(0x10100) && watch().note_buffer(0x10140) && !watch().note_buffer(0x10100), "a buffer is new once");
    check(watch().buffer_in(0x10100, 64) == 0x10100 && watch().buffer_in(0x10140, 64) == 0x10140, "each list by its own read");
    check(watch().buffer_in(0x10000, 0x1000) == 0x10100, "a wider read takes the list in");
    check(!watch().buffer_in(0x10100, 32) && !watch().buffer_in(0x10120, 64) && !watch().buffer_in(0x10000, 0x120),
          "a read of a part of it is not one");
    pick_watch_read(0x10800, 64);
    check(lines.empty(), "another range's read says nothing");
    pick_watch_read(0x10100, 64);
    check(lines.size() == 1 && has(lines[0], "read 1 times: 0 with an object in it, 1 before any GPU result"), "the first read is told");
    written = true;
    for (uint64_t i = 1; i < kEvery; i++) pick_watch_read(i & 1 ? 0x10140 : 0x10100, 64);
    check(lines.size() == 2 && has(lines[1], "read 3600 times: 0 with an object in it, 1 before"), "only zeros: a count a minute says so");
    memory[0x140 + 60] = 1;   // (the last word: any of them counts)
    pick_watch_read(0x10140, 64), pick_watch_read(0x10140, 64);
    check(lines.size() == 3 && has(lines[2], "3601 times: 1 with an object in it") && has(lines[2], "the first object") &&
          has(lines[2], "0x10140, present 77"), "the first object is told, once");
    for (uint64_t i = 0; i < kBuffers; i++) watch().note_buffer(0x20000 + i * 64);
    check(!watch().buffer_in(0x10100, 64) && watch().buffer_in(0x20000, 64), "a new scene's buffers take the oldest ones' places");
    if (failures) return 1;
    std::printf("PASS: what the log says of Ultrahand's candidate list\n");
    return 0;
}
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="clang++")
    args = ap.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    inv = block(replay, "void invalidate(uint64_t gpu, uint64_t size) {")
    assert inv.index("~PickRead() { pick_watch_read(gpu, size); }") < inv.index("return"), \
        "invalidate: the read is watched on every way out, after its wait"
    assert "if (kept) pick_watch_read(gpu, size);" in block(replay, "int invalidate_quick("), \
        "invalidate_quick: a read that needs no wait is watched too"
    at = draw.index("p.key == pick_watch::kProgram")
    note = draw[at:at + 700]
    assert "totk_taa::is_totk(" in note and "note_buffer(addr)" in note, "vk_draw.cpp: TotK's build alone"
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp) / "t.cpp", Path(tmp) / "t.exe"
        src.write_text(FIXTURE.replace("@CUT@", block(replay, "void pick_watch_read(")), encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu/vk"), str(src), "-o", str(exe)],
                       check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == "__main__":
    raise SystemExit(main())
