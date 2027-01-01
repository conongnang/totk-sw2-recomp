"""What is tried for a render target before it goes to system memory because video memory is full (gpu/vk/vram_spill_retry.h), compiled
and run: each step once, the next only when the one before did not do, no try after a step that freed nothing. No GPU or game.

python -I -B tests/test_vram_spill_retry.py [--cxx g++]
"""
import argparse
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

RULES = r'''
#include "vram_spill_retry.h"
#include <string>
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
using vram_spill_retry::Outcome;
struct Card {   // (a card with `room` bytes free, and what each step can free)
    uint64_t room, reap, pool, staging;
    std::string did;
    uint64_t want = 22 << 20;
    Outcome run() {
        return vram_spill_retry::try_device_local(
            want, [&](bool own) { did += own ? 'o' : 's'; return room >= want; },
            [&](uint64_t w) { did += 'r'; CHECK(w == want); room += reap; return reap; },
            [&](uint64_t w) { did += 'p'; CHECK(w == want); room += pool; return pool; },
            [&](uint64_t w) { did += 'a'; CHECK(w == want); room += staging; return staging; });
    }
};
int main() {
    const uint64_t MB = 1 << 20;
    Card a{30 * MB, 99 * MB, 99 * MB, 99 * MB, ""};
    CHECK(a.run() == Outcome::dedicated && a.did == "o");            // (room for its own size: nothing is asked of the others)
    Card b{0, 30 * MB, 99 * MB, 99 * MB, ""};
    CHECK(b.run() == Outcome::reaped && b.did == "oro");
    Card c{0, 0, 30 * MB, 99 * MB, ""};
    CHECK(c.run() == Outcome::pool && c.did == "orpo");              // (nothing on its way out: no try after it)
    Card d{0, 8 * MB, 8 * MB, 16 * MB, ""};
    CHECK(d.run() == Outcome::staging && d.did == "orosposao");      // (the three together)
    Card e{0, 1 * MB, 1 * MB, 1 * MB, ""};
    CHECK(e.run() == Outcome::failed && e.did == "orosposaos");      // (every step once, both ways after each)
    Card f{0, 0, 0, 0, ""};
    CHECK(f.run() == Outcome::failed && f.did == "orpa");
    // the last 64 MB of a small card are the targets': a texture that needs new memory there gets none, on a larger card as before
    using vram_spill_retry::for_targets;
    CHECK(!for_targets(1900 * MB, 2048 * MB, 20 * MB, 2048 * MB) && for_targets(1970 * MB, 2048 * MB, 20 * MB, 2048 * MB));
    CHECK(for_targets(2048 * MB, 2048 * MB, 1, 2048 * MB) && for_targets(4040 * MB, 4096 * MB, MB, 4096 * MB));
    CHECK(!for_targets(8180 * MB, 8192 * MB, MB, 8192 * MB) && !for_targets(1 * MB, 0, MB, 2048 * MB) && !for_targets(2048 * MB, 2048 * MB, 1, 0));
    for (Outcome o : {Outcome::failed, Outcome::dedicated, Outcome::reaped, Outcome::pool, Outcome::staging})
        CHECK(*vram_spill_retry::outcome_name(o));
    std::printf("PASS the room made for a render target\n");
}
'''

NEEDLES = (   # (what the sources must still have: where the rules are asked)
    ("gpu/vk/vk_vma.cpp", 'vram_spill_retry::for_targets(h.usage, h.budget, mr->size, device_local_heap_bytes())'),
    ("gpu/vk/vk_vma.cpp", 'vram_spill_retry::try_device_local(asked.size, try_alloc, reap_vram, pool_drain_for_vram, staging_drain_for_vram)'),
    ("gpu/vk/vk_vma.cpp", 'env_on_or("RX_VK_TARGET_VRAM_RETRY", 1)'),
    ("gpu/vk/vk_texture.cpp", 'if (!want || !in_target_create) return 0;'),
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
