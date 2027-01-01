"""The blocks a card of 2 or 3 GB takes its video memory in (gpu/vk/low_vram.h), compiled and run. In those of the larger cards 240 MB of a full
2 GB card was free space, walking through Lookout Landing. No GPU or game.

python -I -B tests/test_low_vram.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "low_vram.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace low_vram;
int main() {
    CHECK(small_card(2048 * kMB) && small_card(3072 * kMB) && !small_card(4078 * kMB) && !small_card(0));
    // half the size on a small card alone, whatever the rule for the others is; never more than it
    CHECK(texture_block(2048 * kMB, 32 * kMB) == 16 * kMB && texture_block(4078 * kMB, 32 * kMB) == 32 * kMB && texture_block(0, 32 * kMB) == 32 * kMB);
    CHECK(default_block(3072 * kMB, 32 * kMB) == 16 * kMB && default_block(16384 * kMB, 64 * kMB) == 64 * kMB);
    CHECK(target_block(2048 * kMB, 16 * kMB) == 8 * kMB && target_block(4078 * kMB, 16 * kMB) == 16 * kMB && target_block(2048 * kMB, 4 * kMB) == 4 * kMB);
    std::printf("PASS low VRAM blocks\n");
}
'''

NEEDLES = (   # (what the sources must still have: where the rules are asked)
    ("gpu/vk/vk_vma.cpp", 'low_vram::texture_block(device_local_heap_bytes(), 32ull << 20);'),
    ("gpu/vk/vk_vma.cpp", 'std::min<uint64_t>(image_block(), vram_size_class::kSmallBlockBytes)'),
    ("gpu/vk/vk_vma.cpp", 'low_vram::default_block(device_local_heap_bytes(), ci.preferredLargeHeapBlockSize);'),
    ("gpu/vk/vk_vma.cpp", 'low_vram::target_block(device_local_heap_bytes(),'),
)


def check_source():
    for name, needle in NEEDLES:
        if needle not in (ROOT / name).read_text(encoding="utf-8"):
            raise SystemExit("FAIL: %s no longer has: %s" % (name, needle))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "rules.cpp"
        src.write_text(RULES, encoding="utf-8")
        exe = Path(tmp) / ("rules.exe" if os.name == "nt" else "rules")
        subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu/vk"), str(src), "-o",
                        str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
