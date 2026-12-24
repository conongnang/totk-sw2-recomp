"""The motion variant of TotK's vertex shaders (gpu/vk/totk_motion_spirv.h): gpu/vk/tests/totk_motion_spirv_test.cpp makes modules
of the translator's shape (nothing of the game's), runs the variants made of them and checks that the position is this frame's
and the location 0 output the position from the frame before's moving blocks, and that a position the variant cannot compute is
refused with its reason. No game, GPU or Vulkan.

python -I -B tests/test_totk_motion_spirv.py [--cxx g++]
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def need(ok, why):
    if not ok:
        raise SystemExit("FAIL: " + why)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "totk_motion_spirv_test.exe"
        r = subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-O1",
                            str(VK / "tests" / "totk_motion_spirv_test.cpp"), "-o", str(exe)],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        need(not r.returncode, "totk_motion_spirv_test.cpp did not build:\n" + r.stdout)
        r = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        need(not r.returncode and "all checks passed" in r.stdout, "totk_motion_spirv_test.cpp failed:\n" + r.stderr + r.stdout)
    print("PASS totk motion spirv: " + r.stdout.strip())


if __name__ == "__main__":
    main()
