"""A storage buffer ends with its memory pool (gpu/vk/storage_range.h, vk_draw.cpp's storage descriptors; no game/GPU).

Builds and runs tests/test_storage_range.cpp, and checks that the draw's storage descriptors use the rule.

Run with python -I -B tests/test_storage_range.py [--cxx clang++].
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    rule, bind = draw.find("size = storage_range::in_pool(size, end - addr)"), draw.find("? fast_read_bind(base, n)")
    if not 0 <= rule < bind:
        raise SystemExit("FAIL: vk_draw.cpp does not end a storage buffer with its pool before it binds it")
    with tempfile.TemporaryDirectory(prefix="storage-range-") as tmp:
        exe = Path(tmp) / "storage_range.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/test_storage_range.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
