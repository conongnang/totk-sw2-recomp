"""Depth twins (gpu/vk/depth_twin.h, vk_texture.cpp, vk_draw.cpp): a depth-compare sampler over an R32_SFLOAT or R16_UNORM
view, where the device compares only depth formats (AMD), reads a D32_SFLOAT or D16_UNORM twin of the texture, copied from
it whenever it was written since. Before, the renderer bound nothing there and TotK drew no shadows (fix/shadows). Compile
and run the rule, and check the renderer uses it: the guard asks for the twin, both the draw and the dispatch path copy
it, a twinned program's draws build their descriptors each time, the texture's writes are counted and the twin goes with
the texture. No game or GPU is needed.
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]


def need(path, needles):
    src = (ROOT / path).read_text(encoding="utf-8")
    for needle in needles:
        if needle not in src:
            raise SystemExit(f"{path} no longer has: {needle}")
    return src


def check_source():
    draw = need("gpu/vk/vk_draw.cpp", [
        '#include "depth_twin.h"',
        "depth_twin::wanted((uint32_t)format, comparison, compares)",
        "texture_view_of(handle, vt, ViewUse::Sample, texture_depth_twin_format(format), &twin_tex, nullptr)",
        "if (twinned) out.twin_samples.push_back(tex);",
        "guard_depth_comparison(view, texture, format, comparison, table, program, element);",
        "!twin_rebuild &&",
        "p.samples_twin.store(true, std::memory_order_relaxed);",
    ])
    # (the draw's copy after the pass ends, the dispatch's after its descriptors)
    if draw.count("texture_depth_twin_sync(cmd, t);") != 2:
        raise SystemExit("vk_draw.cpp: the draw and the dispatch path should each copy the depth twins they sample")
    if draw.count("twin_samples.push_back(tex)") != 2:
        raise SystemExit("vk_draw.cpp: both texture loops of build_descriptors should note the twins they bind")
    # (a twin's binding is never kept by the descriptor memo: a hit would skip its copy)
    if draw.count("!twinned && handle != 0 && samp != VK_NULL_HANDLE") != 2:
        raise SystemExit("vk_draw.cpp: the descriptor memo should not keep a twin's binding")
    tex = need("gpu/vk/vk_texture.cpp", [
        '#include "depth_twin.h"',
        "bool texture_depth_twin_sync(VkCommandBuffer cmd, Texture* tex)",
        "depth_twin::stale(twin.copied, twin.copied_seq, tex->write_seq)",
        "vkCmdCopyImageToBuffer(cmd, tex->image, VK_IMAGE_LAYOUT_GENERAL, twin.buffer",
        "vkCmdCopyBufferToImage(cmd, twin.buffer, twin.image, VK_IMAGE_LAYOUT_GENERAL",
        "delete tex.twin;",
        "vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, level0, nlevels, layer0, nlayers};",
    ])
    if tex.count("tex->write_seq++;") < 2:
        raise SystemExit("vk_texture.cpp: GPU writes and uploads should both count as writes the twin is copied after")
    need("gpu/vk/vk_shader.h", ["mutable std::atomic<bool> samples_twin{false};"])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="depth-twin-") as tmp:
        exe = Path(tmp) / "depth-twin"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                        str(ROOT / "tests/depth_twin_test.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
