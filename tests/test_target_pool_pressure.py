"""The render target pool's bound while video memory is short (gpu/vk/target_pool.h pressure_cap), compiled and run.

It was nothing at all past 97% of the allowance, so a card that stays there destroyed every transient target and made it again a frame
later. No GPU or game.

python -I -B tests/test_target_pool_pressure.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "target_pool.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main() {
    const uint64_t MB = 1ull << 20;
    using mkwvk::target_pool::pressure_cap;
    CHECK(pressure_cap(170 * MB, 0) == 170 * MB && pressure_cap(170 * MB, 1) == 85 * MB && pressure_cap(170 * MB, 2) == 48 * MB);
    CHECK(pressure_cap(768 * MB, 2) == 48 * MB && pressure_cap(64 * MB, 2) == 32 * MB);
    for (uint64_t full = 0; full <= 768 * MB; full += 32 * MB)   // (never more at a higher level)
        CHECK(pressure_cap(full, 0) >= pressure_cap(full, 1) && pressure_cap(full, 1) >= pressure_cap(full, 2));
    CHECK(pressure_cap(0, 2) == 0);   // (the pool off stays off)
    std::printf("PASS the pool's bound under pressure\n");
}
'''

NEEDLES = (   # (what the sources must still have: where the rules are asked)
    ("gpu/vk/vk_texture.cpp", 'target_pool::pressure_cap(full_cap, pool_pressure'),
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
