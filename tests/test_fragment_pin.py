# SPDX-License-Identifier: GPL-3.0-or-later
"""Which fragment stages are held to 32 lanes (gpu/vk/fragment_pin.h, used by gpu/vk/vk_draw.cpp pin_graphics; issue 21).

By default every one is, as before, but on RADV with an RDNA 2 GPU (tests/test_device_policy.py). With RX_VK_FRAGMENT_PIN=lanes,
or there, only those with a subgroup operation are, and on RADV the very large; the driver picks the lanes of the others. A stage
that can tell its lanes must never lose the pin: it was translated for 32.

Compiles the rule and checks it: each subgroup flag keeps a fragment stage's pin, a stage without one loses it only with
"lanes", other stages keep it whatever they use, the limits' edges, the switch's values, and that what is prepared under one choice
is not taken for the other's (the marker's word). And the source: build_graphics pins through pin_graphics, which asks the
rule with the stage's record (compute_stage_uses, whose flags tests/test_compute_pin.py checks), and the policy leaves it off by
default. No game or GPU is needed.

python -I -B tests/test_fragment_pin.py [--cxx g++]
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

MAIN = r"""
#include "../gpu/vk/fragment_pin.h"
#include <cstdio>
#include <initializer_list>
using compute_pin::Uses;
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL: %s\n", what); fails++; } } while (0)
int main() {
    const Uses plain;
    using fragment_pin::Size;
    const Size small{1000, 10};
    CHECK(fragment_pin::needed(false, false, true, plain, true, small), "all: a fragment stage without subgroup operations is pinned");
    CHECK(!fragment_pin::needed(true, false, true, plain, true, small), "lanes: it is left to the driver");
    CHECK(fragment_pin::needed(true, false, false, plain, true, small), "lanes: another stage keeps its pin");
    CHECK(fragment_pin::needed(true, false, true, plain, false, small), "lanes: SPIR-V that depends on the subgroup keeps the pin");
    CHECK(!fragment_pin::needed(true, false, true, plain, true, Size{900000, 9000}), "no limits: a large one is left to the driver too");
    CHECK(!fragment_pin::needed(true, true, true, plain, true, Size{27000, 620}), "the limits: one at both is free");
    CHECK(fragment_pin::needed(true, true, true, plain, true, Size{27001, 0}), "the limits: too many words");
    CHECK(fragment_pin::needed(true, true, true, plain, true, Size{1000, 621}), "the limits: too many phis");
    CHECK(fragment_pin::needed(true, true, true, plain, true, Size{}), "the limits: one not counted is pinned");
    const uint32_t none = fragment_pin::tag(false, true), lanes = fragment_pin::tag(true, false), deck = fragment_pin::tag(true, true);
    CHECK(none == 0 && lanes && deck && lanes != deck && lanes < 256 && deck < 256, "a tag for each choice, none for all pinned");
    const uint64_t words[] = {1, 0, 0x123456789abcdef0ull};
    for (uint64_t w : words) {
        CHECK(fragment_pin::marker_word(w, none) == w, "all pinned: the marker as it was");
        for (uint32_t a : {none, lanes, deck})
            for (uint32_t b : {none, lanes, deck})
                CHECK(fragment_pin::marker_fits(3, fragment_pin::marker_word(w, a), b) == (a == b), "a marker holds for its own choice alone");
    }
    CHECK(fragment_pin::marker_word(1, deck) != fragment_pin::marker_word(2, deck), "the coverage stays told apart");
    CHECK(fragment_pin::marker_fits(2, 0, none) && !fragment_pin::marker_fits(2, 0, deck), "an old marker of two words is all pinned");
    void (*flags[])(Uses&) = {[](Uses& u) { u.vote = true; }, [](Uses& u) { u.mask = true; },
                              [](Uses& u) { u.invocation_id = true; }, [](Uses& u) { u.shuffles = true; },
                              [](Uses& u) { u.quad_shuffles = true; }, [](Uses& u) { u.matrix = true; },
                              [](Uses& u) { u.fswzadd = true; }};
    for (auto set : flags) {
        Uses u;
        set(u);
        CHECK(fragment_pin::needed(true, false, true, u, true, small) && fragment_pin::needed(false, false, true, u, true, small),
              "a subgroup flag keeps the pin");
    }
    CHECK(fragment_pin::parse("lanes") == 1 && fragment_pin::parse("all") == 0, "the switch's two values");
    CHECK(fragment_pin::parse("1") == -1 && fragment_pin::parse("") == -1 && fragment_pin::parse(nullptr) == -1, "any other text: the default");
    std::printf(fails ? "fragment_pin: FAILED\n" : "fragment_pin: ok\n");
    return fails ? 1 : 0;
}
"""


def check_source():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    start = draw.index("VkPipeline build_graphics(const Program& p, const NvnState& s, const Targets& at, VkPrimitiveTopology topo, int part, bool* cold) {")
    stages = draw[start:draw.index("// vertex input: the attributes", start)]
    if "pin_graphics(si, st);" not in stages or "pin_subgroup(" in stages:
        raise SystemExit("build_graphics does not pin its stages through pin_graphics")
    start = draw.index("void pin_graphics(VkPipelineShaderStageCreateInfo& si, const Stage& st) {")
    if ("if (fragment_pin::needed(dev.policy.fragment_pin_lanes, dev.policy.fragment_pin_limits, st.vk_stage == VK_SHADER_STAGE_FRAGMENT_BIT,"
            not in draw[start:draw.index("\n}", start)]):
        raise SystemExit("pin_graphics does not ask fragment_pin::needed before it pins a stage")
    start = draw.index("uint64_t warmed_stamp(bool libraries) {")
    if "pin_tag()" not in draw[start:draw.index("\n}", start)]:
        raise SystemExit("warmed_stamp leaves out the fragment stages' lanes: libraries made for one choice would be taken for the other's")
    cache = (ROOT / "gpu/vk/vk_progcache.cpp").read_text(encoding="utf-8")
    if cache.count(".lane_free = fallback_lanes::spirv_lane_free(") != cache.count(".words = (uint32_t)"):
        raise SystemExit("a place that reads a stage's SPIR-V does not count its words: the limits would pin it there alone")
    policy = (ROOT / "gpu/vk/device_policy.h").read_text(encoding="utf-8")
    if "bool fragment_pin_lanes = false;" not in policy or "p.fragment_pin_lanes = v == 1" not in policy:
        raise SystemExit("the policy's fragment_pin_lanes is not off by default, or RX_VK_FRAGMENT_PIN no longer sets it")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="fragment-pin-") as tmp:
        src, exe = Path(tmp) / "t.cpp", Path(tmp) / "t"
        src.write_text(MAIN.replace("../gpu/vk/fragment_pin.h", (ROOT / "gpu/vk/fragment_pin.h").as_posix()), encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=60)


if __name__ == "__main__":
    main()
