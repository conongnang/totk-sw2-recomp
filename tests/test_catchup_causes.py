"""TotK NS2E: which of the game's calls waited for the render thread (gpu/vk/catchup_causes.h; no game or GPU needed).

The rules alone, on a made-up clock: a call that waits for nothing is counted as a call and nothing else; the waits inside a
call are its cause's, and its whole time runs from its first wait; a cause learned under way takes them; a wait outside any
call is one of the others; one line a cause names the thread and the range; the line starts from 0 again. Then vk_replay.cpp:
every place that can wait for the queue is inside a call with a cause, and the counts are logged beside the render thread's line.

python -I -B tests/test_catchup_causes.py [--cxx g++]
"""
import argparse
import re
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
#include <string>
#include <thread>
#include <vector>
#include "catchup_causes.h"
static std::vector<std::string> lines;
void mkwvk::logf(const char* f, ...) {
    char b[600];
    va_list a;
    va_start(a, f), std::vsnprintf(b, sizeof b, f, a), va_end(a);
    lines.push_back(b);
}
static int failures;
static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}
using namespace mkwvk;
static int64_t at;
static int64_t clock_reads;
static int64_t fake_now() { return clock_reads++, at; }
constexpr int64_t kMs = 1000000;
static void queue(int64_t ms, int64_t jobs = 1) {
    const int64_t t0 = at;
    at += ms * kMs;
    catchup::queue_waited(t0, ms * kMs, jobs);
}
static void gpu(int64_t ns) {
    const int64_t t0 = at;
    at += ns;
    catchup::gpu_waited(t0, ns);
}
static std::string said() {
    char b[1024];
    catchup::line(b, sizeof b);
    return b;
}
int main() {
    catchup::now = fake_now;
    at = 5 * kMs;
    for (int i = 0; i < 4; i++) catchup::Held h(catchup::kReadback, 0x1000, 64);
    check(clock_reads == 0, "a call that waits for nothing reads no clock");
    check(said() == "none", "and says nothing");
    {
        catchup::Held h(catchup::kReadTexels, 0x5000, 0x2000);
        at += 7 * kMs;   // (before its first wait: not held)
        queue(6, 30), gpu(3 * kMs);
        at += kMs;   // (the copy)
    }
    { catchup::Held h(catchup::kReadTexels); }
    check(lines.size() == 1 && lines[0].find("held 10.00 ms by ReadTexels 0x5000 +0x2000: 6.00 ms for 30 jobs") != std::string::npos &&
          lines[0].find("3.00 ms for the GPU") != std::string::npos, "the thread held says so, with the range and what for");
    {
        catchup::Held h(catchup::kReadTexels, 0x9000, 1);
        queue(20);
    }
    check(lines.size() == 1, "once a cause and line");
    {
        catchup::Held h(catchup::kReadback, 0, 1);
        h.cause(catchup::kReadbackTexture);
        queue(1), queue(1);   // (two catch-ups in one call)
    }
    check(lines.size() == 2 && lines[1].find("a readback in a texture") != std::string::npos, "each cause has its own");
    std::thread([] { queue(4); }).join();   // (another thread: no call open there)
    const std::string s = said();
    std::printf("      %s\n", s.c_str());
    check(s == "ReadTexels 2 (2 of 3 calls held, 30.0 ms in all: 26.0 the render thread, 3.0 the GPU; the longest 20.0); "
               "a readback in a texture 2 (1 of 1 calls held, 2.0 ms in all: 2.0 the render thread, 0.0 the GPU; the longest 2.0); "
               "others 1 (1 of 1 calls held, 4.0 ms in all: 4.0 the render thread, 0.0 the GPU; the longest 4.0)",
          "the line has each cause's catch-ups, calls and times");
    check(said() == "none", "and starts from 0 again");
    {
        catchup::Held h(catchup::kQueueFinish);
        gpu(5000);   // (done already)
    }
    check(said() == "none", "a GPU that was done already is no wait");
    {
        catchup::Held h(catchup::kQueueFinish);
        gpu(8 * kMs);
    }
    check(lines.size() == 3 && said().find("nvnQueueFinish 0 (1 of 1 calls held, 8.0 ms") == 0,
          "a wait for the GPU alone counts, and is told again after a line");
    for (const bool found : {false, true, false}) {
        catchup::Held h(catchup::kRemap, 0x10000000000, 0x10000);
        queue(9), catchup::remap_looked(found);
    }
    const std::string r = said();
    std::printf("      %s\n", r.c_str());
    check(r.find("Finalize 3 (3 of 3 calls held, 27.0 ms in all") != std::string::npos &&
          r.find(", of 3 that waited to learn what the GPU drew there 1 found a texture") != std::string::npos,
          "the remaps say how many waits found a texture");
    check(said() == "none", "and those counts start from 0 again too");
    char tiny[8];
    {
        catchup::Held h(catchup::kQueueFinish);
        queue(1);
    }
    catchup::line(tiny, sizeof tiny);
    check(std::string(tiny).size() < sizeof tiny, "a short buffer is not overrun");
    if (failures) return 1;
    std::printf("PASS: the catch-ups by cause\n");
    return 0;
}
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="clang++")
    args = ap.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    # every caller of wait_queue_empty and finish is inside a call with a cause (a new one: give it a cause here and there)
    scopes = {"void invalidate(uint64_t gpu, uint64_t size) {": "catchup::kReadback,",
              "void vmap_changing(uint64_t gpu, uint64_t size) {": "catchup::kRemap,",
              "void read_texels(const nvn_tex* t,": "catchup::kReadTexels,",
              "void write_texels(const nvn_tex* t,": "catchup::kWriteTexels,"}
    waits = re.compile(r"(?<!void )\b(?:wait_queue_empty|finish)\(\)")
    code = re.sub(r"//[^\n]*", "", replay)
    seen = 0
    for head, cause in scopes.items():
        body = re.sub(r"//[^\n]*", "", block(replay, head))
        assert body.index("catchup::Held held(" + cause) < waits.search(body).start(), head + " waits before its cause is known"
        seen += len(waits.findall(body))
    inv = block(replay, "void invalidate(uint64_t gpu, uint64_t size) {")
    assert inv.index("held.cause(catchup::kReadbackTexture);") < inv.index("if (!texture_gpu_written_in(gpu, size)) {"), \
        "invalidate: a readback in a texture has its own cause"
    seen += len(waits.findall(re.sub(r"//[^\n]*", "", block(replay, "void early_check_read("))))   # (called by invalidate alone)
    assert code.count("early_check_read(") == 2, "early_check_read has another caller than invalidate"
    fin = block(replay, "\nvoid finish() {")
    assert "catchup::gpu_waited(" in fin, "finish: the GPU's part is not counted"
    seen += len(waits.findall(re.sub(r"//[^\n]*", "", fin)))
    table = block(replay, "t.nvn_finish = [] {")
    assert "catchup::Held held(catchup::kQueueFinish);" in table, "nvnQueueFinish has no cause"
    seen += len(waits.findall(table))
    total = len(waits.findall(code))
    assert total == seen, "vk_replay.cpp waits for the queue at %d places, %d of them in a call with a cause" % (total, seen)
    assert "catchup::queue_waited(t0, ns, jobs);" in block(replay, "void wait_queue_empty() {"), "a catch-up is not counted by cause"
    assert "catchup::remap_looked(listed_after);" in block(replay, "void vmap_changing(uint64_t gpu, uint64_t size) {"), \
        "vmap_changing does not say what its wait found"
    log = block(replay, "void bh_log() {")
    assert log.index('"vk: the render thread (600') < log.index('"vk: catch-ups by cause (600 presents): %s"'), \
        "the causes are not logged beside the render thread's line"
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = Path(tmp) / "t.cpp", Path(tmp) / "t.exe"
        src.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu/vk"), str(src), "-o", str(exe)],
                       check=True)
        return subprocess.run([str(exe)]).returncode


if __name__ == "__main__":
    raise SystemExit(main())
