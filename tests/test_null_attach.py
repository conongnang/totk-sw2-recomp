"""Issue 18: an empty colour slot gets a dummy attachment on AMD's LLPC compiler, whose driver 26.12.1 drops the outputs after
it, TotK's object-ID picture among them (gpu/vk/null_attach.h, vk_draw.cpp; no game/GPU).

Compiles and runs tests/test_null_attach.cpp (the rules), and checks in vk_draw.cpp that everything the driver is told of a
pass's slots goes through them: the formats of both kinds of pipeline that draw in a pass, the write masks, static and dynamic,
and the pass's views. One of them left out would not match the others. Which drivers get it: tests/test_device_policy.py.
python -I -B tests/test_null_attach.py [--cxx clang++] [--headers <Vulkan headers>]
"""
import argparse
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]


def body(text, head):
    """The function that begins with `head`, to the closing brace in the first column."""
    start = text.index(head)
    return text[start:text.index("\n}\n", start)]


def check_source():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    raw = re.findall(r"pColorAttachmentFormats = at\.color_format", draw)
    told = re.findall(r"pColorAttachmentFormats = null_attach::formats\(dev\.null_attach, at\.color_format, at\.n,", draw)
    if raw or len(told) != 2:
        raise SystemExit(f"a pipeline's formats are the pass's own ({len(raw)}), not null_attach's ({len(told)} of 2)")
    masks = [m for m in re.findall(r"(?:colorWriteMask|d\.wm\[i\]) = ([^;]*);", draw) if "target_write_mask" in m]
    if len(masks) != 2 or any("null_attach::mask(dev.null_attach, at.color_format[i]," not in m for m in masks):
        raise SystemExit(f"a write mask does not leave the dummy out: {masks}")
    begin = body(draw, "void begin_pass(VkCommandBuffer cmd,")
    if "if (dev.null_attach && !at.color_view[i])" not in begin or "null_view(cmd, at.width, at.height, at.samples)" not in begin:
        raise SystemExit("begin_pass does not give an empty slot the dummy's view")
    if "ps.color[i] = at.color_view[i];" not in begin:
        raise SystemExit("the open pass's record is no longer the game's own views: it would never match the next draw's")
    main_cpp = (ROOT / "gpu/vk/vk_main.cpp").read_text(encoding="utf-8")
    if main_cpp.index("device_policy_env(dev.policy,") > main_cpp.index("dev.null_attach = "):
        raise SystemExit("dev.null_attach is decided before the switch is read")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    parser.add_argument("--headers", default=str(ROOT / "tools/vulkan-headers/include"))
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="null-attach-") as tmp:
        exe = Path(tmp) / "null-attach.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-isystem", args.headers,
                        "-I", str(ROOT / "gpu/vk"), str(ROOT / "tests/test_null_attach.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
