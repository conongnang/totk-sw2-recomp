"""The renderer's own compute pipelines do not wait at the compile gate behind a game program's compile (RX_VK_OWN_COMPUTE_NOW;
no game or GPU needed).

shared_compute_pipeline makes the upscale helper's, the texture decoders', FSR 3.1's and the ray tracing passes' pipelines on the
thread that replays the frame. Where the gate is on (compute_gate.h: AMD's proprietary driver among others) each stood in line
behind the workers' compiles, and the picture stood still until those ended: 11 minutes in Longshot's #3313. From Longshot's
gpu/vk/tests/compute/compute_own_turn.cpp (3bf77c86d, its #4586): ComputeTurn, cached_compute and shared_compute_pipeline
(vk_draw.cpp, cut) over the real gate, with a driver that holds a game program's compile until it is let go. The own one is made
meanwhile, and the next game program's still waits. With RX_VK_OWN_COMPUTE_NOW=0, and with the turn taken in line, it fails.

python -I -B tests/test_compute_own_turn.py [--cxx g++] --headers <Vulkan-Headers/include>
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]
ROOT = Path(__file__).resolve().parents[1]
SAYS = "before its own small pipeline"

FIXTURE = r"""
// (tests/test_compute_own_turn.py cuts ComputeTurn, cached_compute and shared_compute_pipeline into this)
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "compute_gate.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

static std::atomic<int> failures{0};
#define CHECK(ok) do { if (!(ok)) std::printf("FAIL line %d: %s\n", __LINE__, #ok), failures++; } while (0)
#define REQUIRE(ok) do { if (!(ok)) { std::printf("FAIL line %d: %s\n", __LINE__, #ok); return 1; } } while (0)
static bool env_on_or(const char* name, bool otherwise) {
    const char* v = std::getenv(name);
    return v ? *v != '0' : otherwise;
}

using namespace std::chrono_literals;

namespace {
// (the renderer around the cuts)
struct ComputeDescribed {
    uint64_t key = 0;
    bool fallback = false;
    uint32_t phis = 0;
};
thread_local ComputeDescribed compute_described;
struct ComputeCompiling {
    ComputeDescribed of;
    bool pinned;
    std::chrono::steady_clock::time_point began;
};
std::mutex compiling_mu;
std::list<ComputeCompiling> compiling;
thread_local const std::atomic<bool>* compute_turn_cancel = nullptr;
thread_local bool compute_turn_cancelled = false;
std::atomic<bool> stopped{false};
bool prepare_stopped() { return stopped; }
void prepare_compiled() {}
void compute_compiled_log(const ComputeCompiling&, int64_t) {}
bool compute_pinned(const VkComputePipelineCreateInfo&) { return compute_described.key != 0; }
bool compute_refused(const ComputeDescribed&, bool) { return false; }
uint64_t compute_weight(const VkComputePipelineCreateInfo& ci) {
    return compute_gate::weight(compute_pinned(ci), compute_described.phis, compute_described.fallback);
}
std::unique_ptr<compute_gate::Gate> the_gate;
compute_gate::Gate& compute_compiles() { return *the_gate; }
// (the PC of #3313: about 3 GB past the reserve)
uint64_t memory_available_mb() { return compute_gate::kReserveMB + 3000; }
struct {
    struct { VkBool32 pipelineCreationCacheControl = VK_TRUE; } vk13;
    VkDevice device = VK_NULL_HANDLE;
} dev;
bool compiles_nothing(VkPipelineCreateFlags f) { return (f & VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT) != 0; }
struct IntelDriverGate {
    bool busy = false;
    explicit IntelDriverGate(bool = false) {}
};
VkResult intel_gate_busy() { return VK_PIPELINE_COMPILE_REQUIRED; }
bool compiles_watched() { return false; }
void vkDestroyPipeline(VkDevice, VkPipeline, const VkAllocationCallbacks*) {}

// The driver: nothing is in its caches, a game program's compile lasts until let_go, the renderer's own ends at once
std::atomic<int> game_in_driver{0}, own_beside_game{0};
std::atomic<bool> let_go{false};
VkResult guarded_compute_held(VkPipelineCache, const VkComputePipelineCreateInfo* ci, VkPipeline* pl) {
    *pl = VK_NULL_HANDLE;
    if (compiles_nothing(ci->flags)) return VK_PIPELINE_COMPILE_REQUIRED;
    if (compute_described.key) {
        game_in_driver++;
        while (!let_go) std::this_thread::sleep_for(1ms);
        game_in_driver--;
    } else if (game_in_driver) {
        own_beside_game++;
    }
    *pl = (VkPipeline)(uintptr_t)1;
    return VK_SUCCESS;
}
template <class Create>
VkResult create_cached(Create create, const VkComputePipelineCreateInfo* ci, VkPipeline* pl) { return create(VK_NULL_HANDLE, ci, pl); }
template <class Create>
VkResult create_watched(Create create, const VkComputePipelineCreateInfo* ci, VkPipeline* pl) { return create(VK_NULL_HANDLE, ci, pl); }

@TURN@
@CACHED@
@SHARED@

// A compile on a thread of its own, as the workers' and the render thread's are
struct Compile {
    std::atomic<bool> done{false};
    VkResult result = VK_NOT_READY;
    VkPipeline pipeline = VK_NULL_HANDLE;
    std::thread thread;
    // key 0: the renderer's own; else a game program's, a mesh fallback stage of that many phis
    Compile(uint64_t key, uint32_t phis) : thread([this, key, phis] {
        VkComputePipelineCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        if (key) {
            compute_described = {key, true, phis};
            result = cached_compute(&ci, &pipeline);
        } else {
            compute_described = {0x55, true, 9000};   // (the game program this thread described last)
            result = shared_compute_pipeline(&ci, &pipeline);
        }
        done = true;
    }) {}
    ~Compile() { join(); }
    void join() {   // (result and pipeline are read after it)
        if (thread.joinable()) thread.join();
    }
    bool made() const { return result == VK_SUCCESS && pipeline; }
};
template <class F>
bool within(std::chrono::milliseconds limit, F&& f) {
    for (const auto end = std::chrono::steady_clock::now() + limit; !f(); std::this_thread::sleep_for(1ms))
        if (std::chrono::steady_clock::now() > end) return false;
    return true;
}
// Ends every compile and every wait: declared after the compiles it covers, so that a check that fails joins them and never hangs
struct Release {
    ~Release() { let_go = true, stopped = true; }
};
}   // namespace

static int own_pipeline() {
    for (bool asked : {false, true}) {
        // (RX_VK_COMPUTE_AT_ONCE=1; else by the memory, which has no room for anything beside the large one)
        the_gate = std::make_unique<compute_gate::Gate>();
        if (asked) the_gate->set(1, false);
        else the_gate->set(0, true, 0, true);
        stopped = false, let_go = false, own_beside_game = 0;
        {
            Compile large(0x7a54, 9000);
            const Release release;
            REQUIRE(within(30s, [] { return game_in_driver == 1; }));
            {
                Compile own(0, 0);
                const bool at_once = within(4s, [&] { return own.done.load(); });
                if (!at_once) std::puts("the render thread waits for a background compile to end before its own small pipeline"), failures++;
                if (!at_once) stopped = true;   // (ends its wait: the check fails, it does not hang)
                if (!within(30s, [&] { return own.done.load(); })) let_go = true;
                own.join();
                CHECK(own.made());
            }
            stopped = false;
            CHECK(own_beside_game == 1);
            CHECK(compiling.size() == 1);   // (the large one's: the renderer's own left the list)
            // (a game program's compile still waits for its turn, and has it once the large one ended)
            Compile next(0x5c94, 100);
            CHECK(!within(400ms, [] { return game_in_driver > 1; }));
            CHECK(!next.done.load());
            let_go = true;
            const bool both = within(30s, [&] { return large.done && next.done; });
            CHECK(both);
            if (!both) stopped = true;
            large.join(), next.join();
            CHECK(large.made());
            CHECK(next.made());
        }
        CHECK(compiling.empty());
    }
    return failures;
}
int main() { return own_pipeline() ? 1 : 0; }
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cxx", default="g++")
    ap.add_argument("--headers", type=Path, required=True)
    args = ap.parse_args()
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    parts = {
        "TURN": block(draw, "struct ComputeTurn {") + ";",
        "CACHED": block(draw, "VkResult cached_compute("),
        "SHARED": block(draw, "VkResult shared_compute_pipeline("),
    }
    env = {k: v for k, v in os.environ.items() if k != "RX_VK_OWN_COMPUTE_NOW"}

    def build(tmp, name, pieces):
        text = FIXTURE
        for key, code in pieces.items():
            text = text.replace("@" + key + "@", code)
        src, exe = Path(tmp) / (name + ".cpp"), Path(tmp) / (name + ".exe")
        src.write_text(text, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers",
                        "-Wno-unused-function", "-pthread", "-I", str(ROOT / "gpu/vk"), "-isystem", str(args.headers), str(src),
                        "-o", str(exe)], check=True)
        return exe

    def run(exe, **more):
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=200, env={**env, **more})

    with tempfile.TemporaryDirectory() as tmp:
        exe = build(tmp, "own_turn", parts)
        done = run(exe)
        print(done.stdout, end="")
        if done.returncode:
            return 1
        off = run(exe, RX_VK_OWN_COMPUTE_NOW="0")
        if not off.returncode or SAYS not in off.stdout:
            print("FAIL: RX_VK_OWN_COMPUTE_NOW=0 does not wait in line as before")
            return 1
        in_line = "if (gate && own) gate->enter_now(weight, memory_available_mb);\n        else if (gate &&"
        assert parts["TURN"].count(in_line) == 1, "ComputeTurn takes the renderer's own turn another way"
        mutant = run(build(tmp, "in_line", {**parts, "TURN": parts["TURN"].replace(in_line, "(void)own;\n        if (gate &&")}))
        if not mutant.returncode or SAYS not in mutant.stdout:
            print("FAIL: passes with the renderer's own pipeline waiting in line")
            return 1
    print("PASS: the renderer's own pipeline is made while a game program's compile holds the gate")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
