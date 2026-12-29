# SPDX-License-Identifier: GPL-3.0-or-later
"""Which fragment stages are held to 32 lanes (gpu/vk/fragment_pin.h, used by gpu/vk/vk_draw.cpp pin_graphics; issue 21).

By default every one is, as before. With RX_VK_FRAGMENT_PIN=lanes only those with a subgroup operation are, and the driver
picks the lanes of the others. A stage that can tell its lanes must never lose the pin: it was translated for 32.

Compiles the rule and checks it: each subgroup flag keeps a fragment stage's pin, a stage without one loses it only with
"lanes", other stages keep it whatever they use, and the switch's values. And the source: build_graphics pins through pin_graphics, which asks the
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
using compute_pin::Uses;
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL: %s\n", what); fails++; } } while (0)
int main() {
    const Uses plain;
    CHECK(fragment_pin::needed(false, true, plain), "all: a fragment stage without subgroup operations is pinned");
    CHECK(!fragment_pin::needed(true, true, plain), "lanes: it is left to the driver");
    CHECK(fragment_pin::needed(true, false, plain), "lanes: another stage keeps its pin");
    void (*flags[])(Uses&) = {[](Uses& u) { u.vote = true; }, [](Uses& u) { u.mask = true; },
                              [](Uses& u) { u.invocation_id = true; }, [](Uses& u) { u.shuffles = true; },
                              [](Uses& u) { u.quad_shuffles = true; }, [](Uses& u) { u.matrix = true; },
                              [](Uses& u) { u.fswzadd = true; }};
    for (auto set : flags) {
        Uses u;
        set(u);
        CHECK(fragment_pin::needed(true, true, u) && fragment_pin::needed(false, true, u), "a subgroup flag keeps the pin");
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
    if ("if (fragment_pin::needed(dev.policy.fragment_pin_lanes, st.vk_stage == VK_SHADER_STAGE_FRAGMENT_BIT, compute_stage_uses(st, 0)))"
            not in draw[start:draw.index("\n}", start)]):
        raise SystemExit("pin_graphics does not ask fragment_pin::needed before it pins a stage")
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
