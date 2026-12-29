"""What TotK's upscaler (FSR 3.1 and the other engines before the bloom) asks for at every draw of the scene, 8,100 a frame at
the opening jump's ledge (docs/totk/branch-issues-0629.md): cut from the renderer's source and run with stand-ins, counted.

 - the scene camera's copy with the frame's jitter in (vk_draw.cpp uniform_range) is written to the card's memory and nothing is
   read back from it: a read there is a trip over PCIe. The copy lies in a page neither may be touched in, and the fault says
   which it was (Linux on x86-64; elsewhere only what the copy holds is checked);
 - whether there is a jitter, and which (vk_temporal.cpp temporal_totk_camera_jitter), is worked out once a frame, and what
   changes it is followed: the next frame, the engine, the scene's and the picture's size, an engine that failed;
 - a draw noted for its object's motion (vk_draw.cpp totk_motion_check) asks nothing of the device about its vertex formats:
   only a pipeline made for one does (vk_totk_motion.cpp pipe_want), and it takes the same formats as before.

No game or GPU required. python -I -B tests/test_fsr_draw_cost.py [--cxx clang++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import between, block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

CAMERA = r"""
#include "totk_taa.h"
#include <cstdio>
#include <cstdlib>
#if defined(__linux__) && defined(__x86_64__)
#include <signal.h>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#define WATCHED 1
#endif
static int reads = 0, writes = 0;
static uint8_t* page = nullptr;
constexpr size_t kPage = 4096;
#ifdef WATCHED
// (the page opened for the one instruction that touched it, and closed again after it)
static void touched(int, siginfo_t* si, void* c) {
    auto* const u = static_cast<ucontext_t*>(c);
    const auto* const at = static_cast<const uint8_t*>(si->si_addr);
    if (at < page || at >= page + kPage) _exit(9);
    (u->uc_mcontext.gregs[REG_ERR] & 2 ? writes : reads)++;
    mprotect(page, kPage, PROT_READ | PROT_WRITE);
    u->uc_mcontext.gregs[REG_EFL] |= 0x100;
}
static void stepped(int, siginfo_t*, void* c) {
    mprotect(page, kPage, PROT_NONE);
    static_cast<ucontext_t*>(c)->uc_mcontext.gregs[REG_EFL] &= ~0x100ll;
}
#endif
struct VkDescriptorBufferInfo { uint64_t buffer = 0, offset = 0, range = 0; };
struct Buf { uint64_t addr = 0, size = 0; };
struct Copy : totk_taa::CamCopy { uint64_t buf = 0; };
struct Rec { uint8_t* mapped = nullptr; uint64_t stream = 7; Copy totk_cam[2]; int totk_cam_next = 0; };
static Rec rec, *cur = &rec;
static uint8_t game[0x200];
static uint64_t used_bytes = 0;
static bool temporal_totk_camera_jitter(uint64_t, float clip[2]) { return clip[0] = 0.0125f, clip[1] = -0.03f, true; }
static uint64_t ub_generation() { return 1; }
static uint64_t memory_capture_view() { return 1; }
static void logf(const char*, ...) {}
static bool ub_read(uint64_t, void* to, uint64_t n) { return std::memcpy(to, game, n), true; }
static bool stream_reserve(uint64_t, uint64_t) { return true; }
static uint64_t stream_alloc(uint64_t n, uint64_t align) {
    const uint64_t at = (used_bytes + align - 1) / align * align;
    return used_bytes = at + n, at;
}
static VkDescriptorBufferInfo camera_copy(const Buf& u, uint32_t index, uint64_t n, uint64_t align) {
    const VkDescriptorBufferInfo bi;
/* COPY */
    return bi;
}
int main() {
    using namespace totk_taa;
#ifdef WATCHED
    page = static_cast<uint8_t*>(mmap(nullptr, kPage, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    struct sigaction a{};
    a.sa_flags = SA_SIGINFO;
    a.sa_sigaction = touched, sigaction(SIGSEGV, &a, nullptr);
    a.sa_sigaction = stepped, sigaction(SIGTRAP, &a, nullptr);
#else
    page = static_cast<uint8_t*>(calloc(1, kPage));
#endif
    cur->mapped = page;
    for (size_t i = 0; i < sizeof game / 4; i++) reinterpret_cast<float*>(game)[i] = 0.37f * (float)(i % 11) - 1.0f + (float)i / 64;
    int fails = 0;
    const auto check = [&](bool ok, const char* what, uint64_t n) {
        if (!ok) fails++, printf("FAIL: %s (a block of %#llx bytes)\n", what, (unsigned long long)n);
    };
    // (the sizes a shader may read: neither matrix, the first, both, and more)
    for (const uint64_t n : {0x40ull, 0x70ull, 0xa0ull, 0xb0ull, 0x130ull, 0x200ull}) {
        rec.totk_cam[0].on = rec.totk_cam[1].on = false;
        const int r0 = reads, w0 = writes;
        const VkDescriptorBufferInfo b = camera_copy({0x1000, n}, 3 + kCameraBinding, n, 64);
#ifdef WATCHED
        const int r = reads - r0, w = writes - w0;
        mprotect(page, kPage, PROT_READ | PROT_WRITE);
        check(!r, "the copy's memory, the card's, was read", n);
        check(w, "the copy was not written there", n);
#else
        (void)r0, (void)w0;
#endif
        uint8_t want[sizeof game];
        std::memcpy(want, game, n);
        float clip[2];
        temporal_totk_camera_jitter(0, clip);
        if (n >= 0x70) jitter_matrix(reinterpret_cast<float*>(want + 0x30), clip);
        if (n >= 0xb0) jitter_matrix(reinterpret_cast<float*>(want + 0x70), clip);
        check(b.buffer == 7 && b.range == n && !std::memcmp(page + b.offset, want, n), "the copy is not the block with the frame's jitter in", n);
        check(n < 0x70 || std::memcmp(page + b.offset, game, n), "the copy has no jitter", n);
#ifdef WATCHED
        mprotect(page, kPage, PROT_NONE);
#endif
        const VkDescriptorBufferInfo again = camera_copy({0x1000, n}, 3 + kCameraBinding, n, 64);
        check(again.offset == b.offset, "the next draw did not take the same copy", n);
    }
    printf("camera copies: %d writes, %d reads\n", writes, reads);
    return fails != 0;
}
"""

QUESTIONS = r"""
#include "totk_taa.h"
#include <atomic>
#include <cstdio>
namespace ur = mkwvk::upscaler_rows;
struct Engine { std::atomic<bool> failed{false}; };
struct State {
    std::atomic<uint64_t> last_frame{0}, totk_pre_frame{0}, totk_cam[2]{}, totk_cam_frame[2]{};
    std::atomic<uint32_t> totk_w{0}, totk_h{0}, totk_pic_w{0}, totk_pic_h{0};
    Engine engines[16];
};
static State state;
static State& st() { return state; }
static uint64_t frame_no = 120;   // (the frames after it have other jitters at 8 phases than at 32)
static uint64_t texture_frame_no() { return frame_no; }
static int mode_now = 0, asked_mode = 0, asked_phases = 0;
static int temporal_mode() { return asked_mode++, mode_now; }
static int slot_of(int mode) { return mode & 15; }
static int totk_jitter_mode() { return 1; }
static bool temporal_totk() { return true; }
static int totk_phases(const State& s) { return asked_phases++, s.totk_pic_w.load() > s.totk_w.load() ? 32 : 8; }
/* RULE */
static int fails = 0;
static void check(bool ok, const char* what) { if (!ok) fails++, printf("FAIL: %s\n", what); }
int main() {
    int engine = -1, none = -1;
    for (int m = 0; m < 16; m++) (totk_taa::pre_bloom_mode(m) ? engine : none) = m;
    if (engine < 0 || none < 0) return printf("FAIL: no engine to ask with\n"), 1;
    mode_now = engine;
    state.totk_cam[0] = 0xCA0, state.totk_w = 2560, state.totk_h = 1440, state.totk_pic_w = 3840, state.totk_pic_h = 2160;
    float first[2], clip[2];
    const auto turn = [&] { frame_no++, state.last_frame = frame_no - 1; };
    const auto ask = [&] { return temporal_totk_camera_jitter(0xCA0, clip); };
    const auto right = [&](int phases) {   // (the jitter of this frame, for the scene's size as it is)
        float px[2], want[2];
        totk_taa::jitter_pixels(frame_no, phases, px), totk_taa::clip_from_pixels(px, state.totk_w, state.totk_h, want);
        return clip[0] == want[0] && clip[1] == want[1];
    };
    turn();
    check(ask() && right(32), "the scene's camera has the frame's jitter");
    first[0] = clip[0], first[1] = clip[1];
    bool same = true;
    for (int draw = 0; draw < 8100; draw++) same = ask() && clip[0] == first[0] && clip[1] == first[1] && same;
    check(same, "every draw of a frame has the same jitter");
    printf("8,101 draws: the engine asked for %d times, the phases %d\n", asked_mode, asked_phases);
    check(asked_mode <= 1, "the engine was asked for at every draw");
    check(asked_phases <= 1, "the jitter's phases were asked for at every draw");
    turn();
    check(ask() && right(32) && (clip[0] != first[0] || clip[1] != first[1]), "the next frame has its own jitter");
    // (what the jitter is made from changed in the frame: the picture's size, as its scale draw is first seen, gives the phases)
    state.totk_pic_w = 2560, state.totk_pic_h = 1440;
    check(ask() && right(8), "the picture's size changed and the jitter's phases did not");
    state.totk_w = 1280, state.totk_h = 720;
    check(ask() && right(32), "the scene's size changed and the jitter did not");
    state.engines[slot_of(engine)].failed = true;
    check(!ask(), "an engine that failed left the jitter on");
    state.engines[slot_of(engine)].failed = false;
    check(ask(), "and it is back with the engine");
    mode_now = none, turn();
    check(!ask(), "no engine from the next frame on, and the jitter stayed");
    mode_now = engine, turn();
    check(ask(), "an engine from the next frame on, and no jitter came");
    state.totk_pre_frame = frame_no;
    check(!ask(), "the engine has run in this frame, and what is drawn after it had a jitter");
    return fails != 0;
}
"""

FORMATS = r"""
#include <cstdint>
#include <cstdio>
#include <vector>
enum VkFormat { VK_FORMAT_UNDEFINED = 0 };
struct nvn_va_st { uint32_t fmt : 8, offset : 14, stream : 5; };
struct NvnState { uint32_t vattr[16]; int nvattr = 16; };
struct TotkMotionDraw { VkFormat attribute[16]{}; };
struct Shape { uint32_t inputs = 0; };
struct Attribute { uint32_t location, binding; VkFormat format; uint32_t offset; };
struct PipeWant { std::vector<Attribute> attributes; };
static int asked = 0;
static VkFormat vertex_format(uint32_t fmt) { return (VkFormat)fmt; }                                                    // (0: the game's own is not known)
static VkFormat supported_vertex_format(VkFormat f) { return asked++, f % 2 ? (VkFormat)(f + 100) : f; }                 // (odd: not on this card)
[[maybe_unused]] static VkFormat vertex_format_taken(VkFormat f) { return supported_vertex_format(f); }
int main() {
    NvnState s;
    for (uint32_t i = 0; i < 16; i++) {
        nvn_va_st a{};
        a.fmt = i, a.offset = i * 4, a.stream = i % 3;
        s.vattr[i] = 0, *reinterpret_cast<nvn_va_st*>(&s.vattr[i]) = a;
    }
    const uint32_t inputs = 0x8f7;   // (location 0 with no format, 3 not read)
    TotkMotionDraw m;
    for (int draw = 0; draw < 5000; draw++) {
        /* NOTE */
    }
    printf("5,000 draws noted: the card's formats asked for %d times\n", asked);
    int fails = 0;
    if (asked) fails++, printf("FAIL: the card was asked for its vertex formats at every draw\n");
    const Shape shape{inputs};
    PipeWant want;
    /* PIPE */
    size_t n = 0;
    for (uint32_t i = 0; i < 16; i++) {
        if (!(inputs >> i & 1)) continue;
        const uint32_t f = i % 2 ? i + 100 : i;
        if (n >= want.attributes.size() || want.attributes[n].location != i || want.attributes[n].format != (VkFormat)f || want.attributes[n].offset != i * 4)
            fails++, printf("FAIL: the pipeline's format at location %u\n", i);
        n++;
    }
    return fails != 0;
}
"""


def pieces():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    temporal = (ROOT / "gpu/vk/vk_temporal.cpp").read_text(encoding="utf-8")
    motion = (ROOT / "gpu/vk/vk_totk_motion.cpp").read_text(encoding="utf-8")
    uniform = block(draw, "VkDescriptorBufferInfo uniform_range(const NvnState& s, const Stage& st, uint32_t index) {")
    rule = [block(temporal, m) for m in ("bool totk_jitter_now(State& s, uint64_t now) {",
                                         "bool temporal_totk_camera_jitter(uint64_t addr, float clip[2]) {")]
    if "\nint temporal_frame_mode() {" in temporal:
        rule.insert(0, block(temporal, "int temporal_frame_mode() {"))
    return {
        "camera": CAMERA.replace("/* COPY */", block(uniform, "if (index == 3 + totk_taa::kCameraBinding) [[unlikely]] {")),
        "questions": QUESTIONS.replace("/* RULE */", "\n".join(rule)),
        "formats": FORMATS.replace("/* NOTE */", between(block(draw, "static void totk_motion_check("),
                                                         "for (uint32_t i = 0; i < 16 && (int)i < s.nvattr; i++)", "totk_motion_note("))
                          .replace("/* PIPE */", block(block(motion, "static PipeWant pipe_want("), "for (uint32_t i = 0; i < 16; i++) {")),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    failed = []
    with tempfile.TemporaryDirectory(prefix="fsr-draw-cost-") as tmp:
        for name, text in pieces().items():
            source, exe = Path(tmp) / f"{name}.cpp", Path(tmp) / f"{name}.exe"
            source.write_text(text, encoding="utf-8")
            subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unknown-warning-option",
                            "-Wno-unused-function", "-Wno-missing-field-initializers", "-I", str(ROOT / "gpu/vk"), str(source), "-o", str(exe)], check=True)
            done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            print(done.stdout.rstrip())
            if done.returncode:
                failed.append(f"{name} ({done.returncode})")
    if failed:
        raise SystemExit("FAIL: " + ", ".join(failed))
    print("PASS fsr draw cost")


if __name__ == "__main__":
    main()
