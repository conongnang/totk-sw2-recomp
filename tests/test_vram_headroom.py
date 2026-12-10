"""The memory headroom (gpu/vk/vk_vma.cpp, gpu/vk/vram_headroom.h): a pool's next block made ahead of need on a thread of its
own, not by the replay thread whose image did not fit (~170 ms a 128 MB block on AMD's driver).

The rules are compiled and run: a spare block is kept only while the heap's use with two blocks more stays under 85% of the
driver's budget (none with no budget), the probe is half a block (the most VMA still puts in a block, and small enough that a
new default block is made whole), and it is never on on an integrated GPU. vk_vma.cpp is checked to use them: VMA's
vkAllocateMemory is the timed wrapper (installed before the allocator is made, the thread started after), a block made by
another thread wakes the thread, a failed allocation drops the spare blocks for a while, the thread's frees wait for a
compaction pass to end (VMA's rule for the allocations a pass offered), and RX_VK_HEADROOM=0 turns it off. No GPU or game.

python -I -B tests/test_vram_headroom.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "vram_headroom.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main() {
    using namespace vram_headroom;
    const uint64_t MB = 1ull << 20, GB = 1ull << 30;
    // a 16 GB card's budget: 85% is 13.6 GB; with 32 MB blocks a spare one is kept up to 13.54 GB of use
    const uint64_t budget = 16 * GB, line = budget / 100 * 85;
    CHECK(keep(8 * GB, budget, 32 * MB));
    CHECK(keep(line - 64 * MB, budget, 32 * MB));
    CHECK(!keep(line - 64 * MB + 1, budget, 32 * MB));
    CHECK(!keep(line, budget, 32 * MB));
    CHECK(!keep(15 * GB, budget, 32 * MB));
    CHECK(!keep(0, 0, 32 * MB));       // (no budget known: none kept)
    CHECK(!keep(1 * GB, budget, 0));   // (no block size: nothing to make)
    // the probe: half a block, which VMA still puts in a block (it gives an allocation over half its own), and for which it
    // makes a whole new default block (a smaller one only when it holds twice the request)
    CHECK(probe_bytes(32 * MB) == 16 * MB && probe_bytes(64 * MB) == 32 * MB);
    CHECK(probe_bytes(64 * MB) * 2 == 64 * MB);
    // on unless RX_VK_HEADROOM says off; never on an integrated GPU
    CHECK(on(true, false) && !on(false, false) && !on(true, true) && !on(false, true));
    // a block of the textures' pools (32 MB) and of VMA's (32-64 MB) wakes the thread; small buffers do not
    CHECK(kWakeBytes <= 32 * MB && kWakeBytes > 1 * MB);
    CHECK(kPeriodMs > 0 && kPeriodMs <= 1000 && kHoldMs >= 10000);
    std::printf("PASS headroom rules\n");
}
'''


def block(text, marker):
    start = text.index(marker)
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


def need(where, text, needles):
    missing = [n for n in needles if n not in text]
    if missing:
        raise SystemExit("FAIL: %s no longer has: %s" % (where, missing[0]))


def check_source():
    vma = (ROOT / "gpu/vk/vk_vma.cpp").read_text(encoding="utf-8")
    init = block(vma, "bool vma_init(PFN_vkGetInstanceProcAddr gipa) {")
    # (the wrapper in VMA's functions before the allocator is made; the thread after, with VMA's default block size)
    need("vma_init()", init, ["headroom_wrap(f);", "headroom_start(ci.preferredLargeHeapBlockSize);"])
    if init.index("headroom_wrap(f);") > init.index("vmaCreateAllocator(&ci, &vma)") or \
            init.index("headroom_start(") < init.index("vmaCreateAllocator(&ci, &vma)"):
        raise SystemExit("FAIL: vma_init(): the wrapper must be in VMA's functions before vmaCreateAllocator, the thread started after")
    need("headroom_wrap()", block(vma, "static void headroom_wrap(VmaVulkanFunctions& f) {"),
         ['vkGetDeviceProcAddr(dev.device, "vkAllocateMemory")', "f.vkAllocateMemory = hr_allocate;"])
    need("headroom_start()", block(vma, "static void headroom_start(uint64_t default_block) {"),
         ['vram_headroom::on(env_on_or("RX_VK_HEADROOM", 1), integrated)', "std::thread(hr_main).detach();", "hr_on.store(true"])
    alloc = block(vma, "VKAPI_ATTR VkResult VKAPI_CALL hr_allocate(")
    # (timed, a block of another thread wakes the thread for its type, a failure holds the spare blocks off)
    need("hr_allocate()", alloc, ["hr_real_allocate(device, info, cb, memory)", "vram_headroom::kWakeBytes",
                                  "hr_types.fetch_or(1ull << info->memoryTypeIndex", "hr_wake();", "vram_headroom::kHoldMs"])
    if alloc.index("hr_types.fetch_or") < alloc.index("if (!hr_on_thread)"):
        raise SystemExit("FAIL: hr_allocate(): the headroom thread's own blocks must not wake it")
    # (frees wait for a compaction pass to end; the reaper's lock)
    need("hr_free()", block(vma, "void hr_free(VmaAllocation a) {"),
         ["std::lock_guard rk(reap_mu);", "if (compact_in_pass) return;", "vmaFreeMemory(vma, x);"])
    need("hr_room()", block(vma, "bool hr_room(uint32_t type, uint64_t block) {"),
         ["hr_hold_until", "vmaGetHeapBudgets(vma, b);", "vram_headroom::keep(h.usage, h.budget, block)"])
    top = block(vma, "void hr_top_up(VmaPool pool, uint32_t type, uint64_t block, VmaAllocation& anchor) {")
    # (no room: the anchor goes; room in a block: the probe freed; a new block: it is the anchor, the old one freed)
    need("hr_top_up()", top, ["if (anchor) hr_free(anchor), anchor = nullptr;", "vram_headroom::probe_bytes(block)",
                              "req.memoryTypeBits = 1u << type;", "ai.pool = pool;", "hr_free(a);", "anchor = a;"])
    need("hr_main()", block(vma, "void hr_main() {"),
         ["hr_on_thread = true;", "VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT", "vram_headroom::kPeriodMs"])


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++")
    a = p.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="vram-headroom-") as tmp:
        src, exe = Path(tmp) / "rules.cpp", Path(tmp) / ("rules.exe" if os.name == "nt" else "rules")
        src.write_text(RULES, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu/vk"), str(src), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: vk_vma.cpp makes the pools' next blocks ahead of need by the headroom rules")


if __name__ == "__main__":
    main()
