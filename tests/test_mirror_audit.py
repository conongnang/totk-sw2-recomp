"""RX_VK_VERIFY_MIRRORS's judgement (gpu/vk/mirror_audit.h), driven with made-up looks at a page: no game, no GPU.

A copy that keeps differing from the game's memory under an unmoved generation is stale, told once, and told again when it
agrees; and not stale: a write on its way, a page that moved during the look, one rewritten between two looks.

python -I -B tests/test_mirror_audit.py [--cxx g++]
"""
import argparse
import shutil
from pathlib import Path
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]
FIXTURE = r'''#include "mirror_audit.h"
#include <cstdio>
#include <cstdlib>
using namespace mirror_audit;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main() {
    const uint32_t s = kSettle;
    std::vector<uint64_t> due;
    {   // stale: a suspect, then told once the time is up, once; then healed
        Judge j;
        CHECK(j.look(7, 5, 11, 11, false, 1) == kSame);
        CHECK(j.look(7, 5, 12, 11, false, 10) == kSuspect);
        CHECK(j.look(7, 5, 12, 11, false, 100) == kSuspect && j.stale() == 0);
        CHECK(j.look(7, 5, 12, 11, false, 10 + s) == kStale && j.stale() == 1);
        CHECK(j.look(7, 5, 12, 11, false, 10 + 3 * s) == kTold);
        CHECK(j.look(8, 5, 12, 11, false, 10 + 3 * s) == kSuspect);   // (another page is its own)
        CHECK(j.look(7, 6, 12, 12, false, 10 + 4 * s) == kHealed && j.stale() == 0);
        CHECK(j.look(7, 6, 12, 12, false, 10 + 5 * s) == kSame);
    }
    {   // a write on its way: its generation comes, and the copy with it
        Judge j;
        CHECK(j.look(7, 5, 12, 11, false, 1) == kSuspect);
        CHECK(j.look(7, 6, 12, 12, false, 2 * s) == kSame);
        CHECK(j.look(7, 6, 13, 12, true, 4 * s) == kMoved);
    }
    {   // rewritten between the looks, by its generation or by its bytes on either side: from the start again
        Judge j;
        CHECK(j.look(7, 5, 12, 11, false, 1) == kSuspect);
        CHECK(j.look(7, 6, 12, 11, false, 2 * s) == kSuspect);
        CHECK(j.look(7, 6, 13, 11, false, 4 * s) == kSuspect);
        CHECK(j.look(7, 6, 13, 10, false, 6 * s) == kSuspect);
        CHECK(j.look(7, 6, 13, 10, false, 7 * s) == kStale);
    }
    {   // the second look is asked for once its time has come, once, and never for a page already told
        Judge j;
        j.look(7, 5, 12, 11, false, 1), j.look(8, 5, 12, 11, false, s / 2);
        j.due(s, 8, due);
        CHECK(due.empty());
        j.due(s + 1, 8, due);
        CHECK(due.size() == 1 && due[0] == 7);
        due.clear(), j.due(s + 2, 8, due);
        CHECK(due.empty());
        CHECK(j.look(7, 5, 12, 11, false, s + 3) == kStale);
        due.clear(), j.due(9 * s, 8, due);
        CHECK(due.size() == 1 && due[0] == 8);
    }
    std::puts("ok");
}
'''


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default=shutil.which("g++") or shutil.which("clang++") or "g++")
    cxx = ap.parse_args().cxx
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        src, exe = Path(d) / "t.cpp", Path(d) / "t.exe"
        src.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-O2", "-static", "-Wall", "-Werror", f"-I{ROOT / 'gpu/vk'}", str(src), "-o", str(exe)],
                       check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
