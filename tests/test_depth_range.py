"""NVN's -1..1 depth range goes to the viewport as it is, as on the console: the vertex stages' own conversion rounded far depths once
more, and what TotK places by them moved as the camera did (gpu/vk/depth_range.h; no game/GPU).

Compiles and runs tests/test_depth_range.cpp. Checks in the sources that the vertex stages and the viewport agree on who converts,
wherever a pipeline is made of the game's vertex stages: both or neither would put every depth wrong.
python -I -B tests/test_depth_range.py [--cxx clang++] [--headers <Vulkan headers>]
"""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def text(name):
    return (VK / name).read_text(encoding="utf-8")


def need(where, source, *parts):
    at = 0
    for part in parts:
        found = source.find(part, at)
        if found < 0:
            raise SystemExit(f"FAIL: {where}: no {part!r}" + (" after the ones before it" if part in source else ""))
        at = found + len(part)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="clang++")
    ap.add_argument("--headers", default="")
    a = ap.parse_args()

    # the device's way is settled after its feature is known; the translator is told the same, and programs of either way are kept apart
    need("vk_main.cpp", text("vk_main.cpp"), "dev.depth_clip_control = dev.depth_clip_control && clip.depthClipControl;",
         'dev.native_depth = dev.depth_clip_control && env_on_or("RX_VK_NATIVE_DEPTH", 1);')
    shader = text("vk_shader.cpp")
    need("vk_shader.cpp make_profile()", shader, "p.support_native_ndc = dev.native_depth;")
    need("vk_shader.cpp translator_stamp()", shader[shader.index("uint64_t translator_stamp()"):], "if (dev.native_depth) {", "add(&native_depth")
    # every pipeline of the game's vertex stages: its viewport state has the clip control chained
    for name, pipelines in (("vk_draw.cpp", 1), ("vk_totk_motion.cpp", 1)):
        source = text(name)
        need(name, source, "const depth_range::ClipControl clip(dev.native_depth, host->depth_minus_w() != 0);", "vp.pNext = clip.next();")
        if len(re.findall(r"vp\.pNext = clip\.next\(\);", source)) != pipelines:
            raise SystemExit(f"FAIL: {name}: not {pipelines} pipeline(s) with the clip control")

    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "depth_range.exe"
        command = [a.cxx, "-std=c++20", "-O2", "-ffp-contract=off", "-Wall", "-Wextra", "-I", str(VK), str(ROOT / "tests" / "test_depth_range.cpp"), "-o", str(exe)]
        if a.headers:
            command[1:1] = ["-I", a.headers]
        subprocess.run(command, check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS")


if __name__ == "__main__":
    main()
