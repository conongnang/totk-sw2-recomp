"""Textures that went to system memory while video memory was full come back once there is room (gpu/vk/vram_return.h), compiled and run:
which ones a look takes, how many, and when a new block may be made for one. No GPU or game.

python -I -B tests/test_vram_return.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "vram_return.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace vram_return;
int main() {
    const uint64_t MB = 1ull << 20;
    // room for new blocks up to 95% of the allowance; none past it, nor with no allowance known
    CHECK(room(1800 * MB, 2048 * MB) / MB == 145 && !room(1950 * MB, 2048 * MB) && !room(0, 0) && !room(2100 * MB, 2048 * MB));
    std::vector<Candidate> c{{0, 3 * MB, 0}, {kUsedWithin + 1, 20 * MB, 1}, {2, 11 * MB, 2}, {1, 16 * MB, 3}, {0, 11 * MB, 4}};
    choose(c, 100 * MB);   // (the largest in use first, 32 MB in all; not the one out of use)
    CHECK(c.size() == 2 && c[0].index == 3 && c[1].index == 2);
    std::vector<Candidate> one{{0, 161 * MB, 0}, {0, 1 * MB, 1}};
    choose(one, 200 * MB);   // (one larger than a look comes alone, or it never would)
    CHECK(one.size() == 1 && one[0].index == 0);
    std::vector<Candidate> big{{0, 61 * MB, 0}, {0, 34 * MB, 1}, {0, 5 * MB, 2}};
    choose(big, 20 * MB);   // (one that cannot fit does not stand before those that may)
    CHECK(big.size() == 1 && big[0].index == 2);
    std::vector<Candidate> many;
    for (size_t i = 0; i < 100; i++) many.push_back({0, 4096, i});
    choose(many, 0);
    CHECK(many.size() == kLookTextures);
    std::vector<Candidate> none;
    choose(none, 0);
    CHECK(none.empty());
    // the texture that makes room for a render target: one out of use first, else the smallest that is large enough; none large enough: none
    const std::vector<Candidate> own{{0, 161 * MB, 0}, {0, 34 * MB, 1}, {0, 61 * MB, 2}, {0, 20 * MB, 3}};
    CHECK(holder(own, 33 * MB) == 1 && holder(own, 50 * MB) == 2 && holder(own, 10 * MB) == 3 && holder(own, 200 * MB) == SIZE_MAX);
    const std::vector<Candidate> idle{{0, 34 * MB, 0}, {500, 161 * MB, 1}, {400, 80 * MB, 2}, {900, 8 * MB, 3}};
    CHECK(holder(idle, 33 * MB) == 2 && holder(idle, 170 * MB) == SIZE_MAX && holder({}, 1) == SIZE_MAX);
    std::printf("PASS textures back in VRAM\n");
}
'''

NEEDLES = (   # (what the sources must still have: where the rules are asked)
    ("gpu/vk/vk_texture.cpp", '    textures_return(used, known ? allowed : 0);'),
    ("gpu/vk/vk_texture.cpp", 'if (!on || !allowed || compact.in_pass || image_compact_active()) return;'),
    ("gpu/vk/vk_vma.cpp", 'VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT'),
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
