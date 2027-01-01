"""Linux: a window that could not be seen and is seen again shows its picture again (gpu/vk/unseen_acquire.h; no GPU).

A Wayland compositor gives a hidden window no image back, so after 100 ms without one the present stops waiting for images
(present_image_with_trial, vk_replay.cpp). A driver that looks at what the compositor sends only inside an acquire that may wait
(issue 4614 of Longshot, on NVIDIA) then never learnt that an image was free: every acquire after that waited 0 ms.

- The present's acquire, cut from vk_replay.cpp with the Linux side of its _WIN32 lines, runs on a model of such a driver and a
  clock: the window is hidden for 2 s and then seen. Images come back within 0.3 s of that, the game is held for no more than
  100 ms once and 5 ms every 250 ms while it is hidden, and both ends are said once. The same with a driver that answers at once.
- The state machine alone, after Longshot's gpu/vk/tests/present/unseen_acquire.cpp (69e6e5e7d).

The Windows side waits without end as before (tests/test_present_image_free.py).

python -I -B tests/test_unseen_acquire.py [--cxx clang++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves this folder off the path)
from srccut import between, block   # noqa: E402
from test_present_image_free import platform_side   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

CHECK = r"""
#include <cstdint>
#include <cstdio>
#include <mutex>
static int failures = 0;
#define CHECK(x) do { if (!(x)) std::printf("FAIL line %d: %s\n", __LINE__, #x), failures++; } while (0)
"""

PRESENT = CHECK + r"""
#include "@HEADER@"
namespace mkwvk {
using VkResult = int; using VkFence = uint64_t; using VkSemaphore = uint64_t;
constexpr VkResult VK_SUCCESS = 0, VK_NOT_READY = 1, VK_TIMEOUT = 2, VK_ERROR_DEVICE_LOST = -4, VK_ERROR_SURFACE_LOST_KHR = -1000000000,
    VK_SUBOPTIMAL_KHR = 1000001003, VK_ERROR_OUT_OF_DATE_KHR = -1000001004, VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT = -1000255000;
struct Dev { int device = 0; uint64_t swapchain = 1, swapchain_generation = 1; std::mutex present_mu; } dev;
struct { bool held = false, ahead = false; uint32_t index = 0; uint64_t generation = 0; } held_image;
VkFence acquire_fence = 1;
VkSemaphore acquire_semaphore = 1;
int64_t now_ns = 1000000000;
int64_t fps_clock() { return now_ns; }
namespace fps_stats { enum { kGpuWait, kPace }; }
void fps_wait(int, int64_t) {}
struct FpsRtWait { explicit FpsRtWait(int) {} ~FpsRtWait() {} };
bool acquire_fence_ready() { return true; }
bool acquire_ahead_counted() { return false; }
void image_waits_note(int64_t) {}
void held_image_drop() { held_image.held = false; }
[[noreturn]] void device_lost() { __builtin_trap(); }
bool present_thread_drain() { return true; }
void invalidate_lost_surface(VkResult) {}
int hidden_said = 0, shown_said = 0;
void logf(const char* text) { (__builtin_strstr(text, "shown again") ? shown_said : hidden_said)++; }

bool seen = true, free_known = true, reads_only_waiting = false;
// The compositor gives images back while the window is seen; the driver knows of it once it has read that
VkResult vkAcquireNextImageKHR(int, uint64_t, uint64_t timeout, VkSemaphore, VkFence, uint32_t* index) {
    if (!seen) free_known = false;
    else if (timeout || !reads_only_waiting) free_known = true;
    if (!free_known) return now_ns += (int64_t)timeout, timeout ? VK_TIMEOUT : VK_NOT_READY;
    *index = 0;
    return VK_SUCCESS;
}
bool image_came = false;
void present() {
    const int64_t fence_t0 = 0;
@ACQUIRE@
    (void)was_ahead, (void)index;
    image_came = true;
}
void hide_and_show(bool waiting) {
    reads_only_waiting = waiting, seen = free_known = true, hidden_said = shown_said = 0;
    const auto frame = [] { image_came = false, present(), now_ns += 16666667; };
    frame();
    CHECK(image_came);
    seen = false;
    int64_t held = 0, longest = 0;
    for (const int64_t t0 = now_ns; now_ns - t0 < 2000000000;) {
        const int64_t before = now_ns;
        frame();
        CHECK(!image_came);
        const int64_t wait = now_ns - before - 16666667;
        if (wait > longest) longest = wait;
        held += wait;
    }
    CHECK(longest == 100000000);
    CHECK(held <= 100000000 + 8 * 5000000);
    CHECK(hidden_said == 1 && shown_said == 0);
    seen = true;
    const int64_t t0 = now_ns;
    while (!image_came && now_ns - t0 < 5000000000) frame();
    CHECK(image_came && now_ns - t0 <= 300000000);
    frame();
    CHECK(image_came && hidden_said == 1 && shown_said == 1);
}
}   // namespace mkwvk
int main() {
    mkwvk::hide_and_show(true);
    mkwvk::hide_and_show(false);
    if (!failures) std::puts("PASS: a hidden window on Wayland is shown again");
    return failures != 0;
}
"""

STATE = CHECK + r"""
#include "@HEADER@"
namespace ua = mkwvk::unseen_acquire;
int main() {
    ua::State s;
    CHECK(s.timeout_for(1, 1'000'000ull) == ua::kNormalTimeoutNs);
    CHECK(s.mark_unseen(100'000'000ull));
    CHECK(!s.mark_unseen(110'000'000ull));
    CHECK(s.timeout_for(1, 200'000'000ull) == 0);
    CHECK(s.timeout_for(1, 349'999'999ull) == 0);
    CHECK(s.timeout_for(1, 350'000'000ull) == ua::kProbeTimeoutNs);
    CHECK(!s.mark_unseen(355'000'000ull));
    CHECK(s.timeout_for(1, 500'000'000ull) == 0);
    CHECK(s.timeout_for(1, 600'000'000ull) == ua::kProbeTimeoutNs);
    CHECK(s.mark_shown() && !s.mark_shown());
    CHECK(s.timeout_for(1, 610'000'000ull) == ua::kNormalTimeoutNs);
    // a swapchain made again is asked as one that is seen, and the lines of the log stay in pairs
    CHECK(s.mark_unseen(700'000'000ull));
    CHECK(s.timeout_for(1, 710'000'000ull) == 0);
    CHECK(s.timeout_for(2, 720'000'000ull) == ua::kNormalTimeoutNs);
    CHECK(!s.unseen && s.mark_shown() && !s.mark_shown());
    CHECK(s.mark_unseen(730'000'000ull));
    CHECK(s.timeout_for(3, 740'000'000ull) == ua::kNormalTimeoutNs);
    CHECK(!s.mark_unseen(750'000'000ull));
    CHECK(s.mark_shown());
    return failures != 0;
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    replay = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    present = block(replay, "void present_image_with_trial(VkImage src, uint32_t sw, uint32_t sh, const int crop[4], VkImageView view,\n"
                            "                              bool source_srgb, bool allow_scale, OutputTrialSource trial, VkFormat framegen_format) {")
    acquire = platform_side(between(present, "    uint32_t index = 0;", "    if (res == VK_ERROR_OUT_OF_DATE_KHR) {"), False)
    header = ROOT / "gpu/vk/unseen_acquire.h"
    with tempfile.TemporaryDirectory(prefix="unseen-acquire-") as tmp:
        for name, text in (("present", PRESENT), ("state", STATE)):
            src, exe = Path(tmp) / (name + ".cpp"), Path(tmp) / (name + ".exe")
            # (without the header: the code before it, which the model then finds at fault)
            include = '#include "@HEADER@"'
            text = text.replace(include, include.replace("@HEADER@", header.as_posix()) if header.is_file() else "")
            src.write_text(text.replace("@ACQUIRE@", acquire), encoding="utf-8")
            subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-format-security",
                            str(src), "-o", str(exe)], check=True)
            if subprocess.run([str(exe)], timeout=60).returncode:
                raise SystemExit("FAIL: " + name)


if __name__ == "__main__":
    main()
