"""RX_VK_VERIFY_WRITES's judgement (gpu/vk/page_verify.h), driven with made-up looks at a page: no game, no GPU.

A change under an unmoved generation is a miss, told once; and not one: a write with its mark set, one whose generation
comes a while after the bytes, a GPU write that lands after its stamp, a page written while it was read.

python -I -B tests/test_page_verify.py [--cxx g++]
"""
import argparse
import shutil
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]
FIXTURE = r'''#include "page_verify.h"
#include <cstdio>
#include <cstdlib>
using namespace page_verify;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main() {
    const uint32_t s = kSettle;
    {   // a store with no mark: suspected, then missed, once
        Pages p;
        CHECK(p.look(7, 11, 5, false, false, 1) == kNew);
        CHECK(p.look(7, 11, 5, false, false, s + 1) == kSame);
        CHECK(p.look(7, 12, 5, false, false, s + 2) == kSuspect);
        CHECK(p.look(7, 12, 5, false, false, s + 100) == kSuspect);
        CHECK(p.look(7, 12, 5, false, false, 2 * s + 2) == kMissed);
        CHECK(p.look(7, 12, 5, false, false, 4 * s) == kSame);
        CHECK(p.look(8, 12, 5, false, false, 4 * s) == kNew);   // (another page is its own)
    }
    {   // the bytes seen before their generation: no miss
        Pages p;
        p.look(7, 11, 5, false, false, 1);
        CHECK(p.look(7, 12, 5, false, false, s + 2) == kSuspect);
        CHECK(p.look(7, 12, 6, false, false, s + 50) == kWritten);
        CHECK(p.look(7, 12, 6, false, false, 3 * s) == kSame);
    }
    {   // a mark waiting, and a page that moved under the read
        Pages p;
        p.look(7, 11, 5, false, false, 1);
        CHECK(p.look(7, 12, 5, true, false, 2 * s) == kWritten);
        CHECK(p.look(7, 13, 5, false, true, 4 * s) == kWritten);
    }
    {   // the GPU's write, landing after its stamp
        Pages p;
        p.look(7, 11, 5, false, false, 1);
        CHECK(p.look(7, 11, 6, false, false, 2 * s) == kWritten);
        CHECK(p.look(7, 12, 6, false, false, 2 * s + 30) == kUnsettled);
        CHECK(p.look(7, 12, 6, false, false, 4 * s) == kSame);
    }
    {   // the hash: every byte counts, and it is never 0
        uint8_t b[kPage] = {};
        const uint64_t h = hash(b, kPage);
        CHECK(h);
        for (size_t i = 0; i < kPage; i++) {
            b[i] = 1;
            CHECK(hash(b, kPage) != h);
            b[i] = 0;
        }
        uint8_t c[37] = {};
        const uint64_t t = hash(c, 37);
        c[36] = 1;
        CHECK(hash(c, 37) != t);
    }
    std::puts("ok");
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default=shutil.which("g++") or shutil.which("clang++") or "g++")
    cxx = ap.parse_args().cxx
    with tempfile.TemporaryDirectory() as d:
        src, exe = Path(d) / "t.cpp", Path(d) / "t.exe"
        src.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-O2", "-static", "-Wall", "-Werror", f"-I{ROOT / 'gpu/vk'}", str(src), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
