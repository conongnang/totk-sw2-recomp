"""A pool whose VRAM mirror did not fit the budget is not taken through the whole attempt again at each part of each frame
(gpu/vk/mirror_retry.h), compiled and run.

With 2 GB of video memory the attempts were 336 a frame at Lookout Landing, each refused. No GPU or game.

python -I -B tests/test_mirror_retry.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "mirror_retry.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main() {
    const uint64_t MB = 1ull << 20, budget = 256 * MB;
    uint64_t held = 250 * MB;
    const auto fits = [&](uint64_t bytes) { return held + bytes <= budget; };
    mirror_retry::Refused r;
    CHECK(!r.answers(10, fits));                 // (never refused: the attempt is made)
    r.note(10, 12 * MB);
    int attempts = 0;
    for (uint64_t epoch = 10; epoch < 10 + 10 * mirror_retry::kStands; epoch++)
        for (int part = 0; part < 2; part++)
            if (!r.answers(epoch, fits)) attempts++, r.note(epoch, 12 * MB);
    CHECK(attempts == 9);                        // (one each time the refusal has stood long enough, not two at every epoch)
    held = 240 * MB;                             // (mirrors given back: room again, and the next attempt is made at once)
    CHECK(!r.answers(10 + 10 * mirror_retry::kStands - 1, fits));
    held = 250 * MB;
    CHECK(r.answers(10 + 10 * mirror_retry::kStands - 1, fits));
    r.clear();
    CHECK(!r.answers(11, fits));
    std::printf("PASS refused mirrors\n");
}
'''

NEEDLES = (   # (what the sources must still have: where the rules are asked)
    ("gpu/vk/vk_memory.cpp", 'if (p->over_budget.answers(mirror_epoch, in_budget)) {'),
    ("gpu/vk/vk_memory.cpp", 'if (!fits) p->over_budget.note(mirror_epoch, take);'),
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
