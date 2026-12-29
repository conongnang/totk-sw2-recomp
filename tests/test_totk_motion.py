"""TotK's per-object motion, which draw of the frame before a draw is (gpu/vk/totk_motion.h): gpu/vk/tests/totk_motion_test.cpp
checks that copies pair by place whatever order they are drawn in, that what stands still, has jumped or was not there keeps the
camera's motion, the limits on what a frame keeps, and that a frame of thousands of draws that stand still has room for them all
and asks for no memory a draw. No game, GPU or Vulkan.

python -I -B tests/test_totk_motion.py [--cxx g++]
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
        exe = Path(tmp) / "totk_motion_test.exe"
        r = subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-O1",
                            str(VK / "tests" / "totk_motion_test.cpp"), "-o", str(exe)],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        need(not r.returncode, "totk_motion_test.cpp did not build:\n" + r.stdout)
        r = subprocess.run([str(exe)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        need(not r.returncode and "all checks passed" in r.stdout, "totk_motion_test.cpp failed:\n" + r.stderr + r.stdout)
    print("PASS totk motion: " + r.stdout.strip())


if __name__ == "__main__":
    main()
