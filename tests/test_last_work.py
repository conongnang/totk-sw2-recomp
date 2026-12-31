"""Issue 33: a lost device's log names the passes and dispatches the GPU had not finished (gpu/vk/last_work.h; no game/GPU).

Compiles and runs tests/test_last_work.cpp, the ring and its report, and checks in the sources that each pass and dispatch is
noted and that device_lost() writes the report, before what may wait for the driver.
python -I -B tests/test_last_work.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def need(text, where, parts):
    at = 0
    for part in parts:
        found = text.find(part, at)
        if found < 0:
            raise SystemExit(f"FAIL: {where}: no {part!r}" + (" after the ones before it" if part in text else ""))
        at = found + len(part)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    args = parser.parse_args()
    draw = (VK / "vk_draw.cpp").read_text(encoding="utf-8")
    need(block(draw, "void end_pass(VkCommandBuffer cmd)"), "end_pass()", ["vkCmdEndRendering(cmd);", "last_work_pass(ps);", "ps.prog = 0;"])
    need(block(draw, "void push_constants(VkCommandBuffer cmd, const Program& p, const Targets* at"), "push_constants()",
         ["if (!at) last_work_dispatch(p);"])
    replay = (VK / "vk_replay.cpp").read_text(encoding="utf-8")
    need(block(replay, "[[noreturn]] void device_lost(const char* why)"), "device_lost()", ["last_work_report(", "checkpoints_report();"])
    with tempfile.TemporaryDirectory(prefix="last-work-") as tmp:
        exe = Path(tmp) / "last-work.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-I", str(VK),
                        str(ROOT / "tests/test_last_work.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
