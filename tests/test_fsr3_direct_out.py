"""Before TotK's bloom, FSR 3.1's last pass writes the scene itself, and the chain's output pass is left out only then.

gpu/vk/vk_temporal.cpp draw_engine gives an engine an image of the chain's and copies the picture out of it with
dlss_out.comp. Before the bloom (pre) that copy changes nothing: the picture is linear light (kSquare off), at the target's
size, and FSR 3.1's accumulate pass has cut what is below 0 already. output_into_target says when the target may be handed
to the engine instead (RX_VK_FSR3_DIRECT_OUT, after Longshot d4d698d78).

1. The real output_into_target, cut from vk_temporal.cpp, over every place, colour, size, engine, format and usage.
2. The sources it relies on: FSR's pass stores max(colour, 0) and nothing after it, the output pass does the same max and
   squares only where kSquare is on, the two output pipelines of linear light have it off, and only FSR 3.1's engine says
   fuses_output.
3. draw_engine leaves out both DLSS 5 and the output pass with it, and keeps to the chain's image with DLSS 5 or the
   alternate debug view.

    python -I -B tests/test_fsr3_direct_out.py --cxx <compiler> --headers <Vulkan-Headers/include>
"""
RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from compiler_command import parse_compiler  # noqa: E402
from srccut import block  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu/vk"

PREFIX = r'''
#include <cstdio>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
'''

MAIN = r'''
int main() {
    int checks = 0, failures = 0;
    const VkImageUsageFlags stored = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    const VkFormat formats[] = {VK_FORMAT_B10G11R11_UFLOAT_PACK32, VK_FORMAT_R16G16B16A16_SFLOAT,
                                VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32};
    for (int bits = 0; bits < 32; bits++)
        for (int f = 0; f < 4; f++) {
            const bool pre = bits & 1, hdr = bits & 2, native = bits & 4, fuses = bits & 8, storage = bits & 16;
            const bool want = pre && hdr && !native && fuses && storage && f < 2;
            const bool got = output_into_target(pre, hdr, native, fuses, formats[f],
                                                storage ? stored : (VkImageUsageFlags)VK_IMAGE_USAGE_SAMPLED_BIT);
            checks++;
            if (got != want) {
                failures++;
                std::fprintf(stderr, "FAIL: pre %d hdr %d native %d fuses %d storage %d format %d: %d\n", pre, hdr, native,
                             fuses, storage, (int)formats[f], got);
            }
        }
    std::printf("output_into_target: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
'''


def need(ok, why):
    if not ok:
        raise SystemExit("FAIL: " + why)


def sources(temporal):
    """What the shortcut takes for granted in the files around it"""
    header = ROOT / "third_party/fidelityfx-sdk/include/FidelityFX/gpu/fsr3upscaler/ffx_fsr3upscaler_accumulate.h"
    body = block(header.read_text(encoding="utf-8"), "void Accumulate(FfxInt32x2 iPxHrPos)")
    cut, store = body.find("data.fHistoryColor = ffxMax(data.fHistoryColor, FfxFloat32x3(0.0f, 0.0f, 0.0f));"), body.find(
        "StoreUpscaledOutput(iPxHrPos, data.fHistoryColor);")
    need(0 <= cut < store, "FSR's accumulate pass does not store its colour cut at 0")
    need("fHistoryColor =" not in body[cut + 30:store] and "fHistoryColor /=" not in body[cut:store],
         "FSR's accumulate pass changes the colour between the cut at 0 and the store")
    out = (VK / "shaders/dlss_out.comp").read_text(encoding="utf-8")
    need("c = max(c, vec3(0.0));\n    if (kSquare) c *= c;\n    imageStore(dst, g, vec4(c, 1.0));" in out,
         "dlss_out.comp does more than the cut at 0 and the square")
    need("static const VkBool32 out_hdr_square = VK_FALSE;" in temporal, "the HDR output pipeline squares the picture")
    need("static const VkBool32 square = VK_FALSE;" in block(temporal, "bool make_rgba_output()"),
         "the RGBA16F output pipeline squares the picture")
    engines = [p.name for p in sorted(VK.glob("*.cpp")) if re.search(r"\.fuses_output\s*=\s*true", p.read_text(encoding="utf-8"))]
    need(engines == ["vk_fsr3.cpp"], "engines that say fuses_output: %s" % engines)


def wiring(temporal):
    """How draw_engine uses it"""
    draw = block(temporal, "bool draw_engine(VkCommandBuffer cmd")
    need('env_on_or("RX_VK_FSR3_DIRECT_OUT", 1)' in draw, "no switch, or not on by default")
    rule = re.search(r"const bool fuse_out = (.*?);", draw, re.S)
    need(rule, "draw_engine never hands the engine the target")
    for part in ("direct_out", "!totk_alternate", "!dlss_nr_running()", "output_into_target(pre, hdr, native, engine.e->fuses_output"):
        need(part in rule.group(1), "the target is handed over without asking for " + part)
    given = draw.find("if (fuse_out) f.output = {out->image, out_view,")
    need(rule.end() < given < draw.find("engine.e->evaluate(cmd, f)"), "the target is not given before the evaluation")
    need("if (!fuse_out && dlss_nr_chain(" in draw, "DLSS 5 runs on the target")
    need("if (!fuse_out && !(pre && totk_alternate && (now & 1))) {" in draw, "the output pass still runs over the target")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--headers", required=True)
    args = parser.parse_args()
    temporal = (VK / "vk_temporal.cpp").read_text(encoding="utf-8")
    need("bool output_into_target(" in temporal, "vk_temporal.cpp has no output_into_target: FSR 3.1's picture takes a pass more")
    code = PREFIX + block(temporal, "bool output_into_target(") + MAIN
    with tempfile.TemporaryDirectory(prefix="fsr3-direct-out-") as tmp:
        cpp = Path(tmp) / "direct_out.cpp"
        exe = Path(tmp) / ("direct_out.exe" if os.name == "nt" else "direct_out")
        cpp.write_text(code, encoding="utf-8")
        cxx = parse_compiler(args.cxx) or [args.cxx]
        subprocess.run([*cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + args.headers, str(cpp), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True)
    sources(temporal)
    wiring(temporal)
    print("FSR 3.1 writes the scene itself before the bloom, and the output pass is left out only then")


if __name__ == "__main__":
    main()
