"""The stage libraries a preparation leaves to play (gpu/vk/libraries_later.h, RX_VK_LIBS_LATER): the record kept across starts, the
shares of the CPUs, and in gpu/vk/vk_draw.cpp what must hold for the switch to be safe: the preparation says a record before it
says the driver's part is done, a start with the switch off makes what was left, a library built in play goes into a cache of its
own and never sets off play's saves, and no thread of it is of the game's priority. And the preparation's bar (vk_progress.h
PrepareBar): the libraries, counted apart from the programs, move it from their first to their last. No game or GPU.

python -I -B tests/test_libraries_later.py [--cxx g++]
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

BAR = r'''#include "vk_progress.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using namespace mkwvk;
int main() {
    // (a first setup as measured: 23,979 programs, 44,186 variants' libraries, 5,208 noted pipelines)
    PrepareBar bar;
    bar.libraries_guess(23979 * 2), bar.guess(0, 23979), bar.guess(2, 5000), bar.skip(1);
    bar.at(0, 23979, 23979);
    const double programs = bar.fraction();
    CHECK(programs > 0.1 && programs < 0.25);   // (52 s of 330)
    double last = programs;
    for (size_t d = 2209; d <= 44186; d += 2209) {   // (each twentieth moves it: it stood still for most of them before)
        bar.libraries(d, 44186);
        const double f = bar.fraction();
        CHECK(f > last + 0.02 && f < 1);
        last = f;
    }
    CHECK(last > 0.85);
    bar.at(2, 0, 5208);
    CHECK(bar.fraction() >= last && bar.fraction() < 1);
    bar.at(2, 5208, 5208);
    CHECK(bar.fraction() == 1);

    PrepareBar none;   // (no libraries on this PC: their guess goes)
    none.guess(0, 100), none.guess(2, 100), none.skip(1), none.libraries_guess(200);
    none.at(0, 100, 100), none.at(2, 100, 100);
    CHECK(none.fraction() == 1);

    PrepareBar driver;   // (a new driver: the libraries alone, no program prepared)
    driver.guess(0, 23979), driver.guess(2, 5000), driver.skip(1);
    driver.libraries(22000, 44000);
    CHECK(driver.fraction() > 0.4 && driver.fraction() < 0.6);
    driver.reach(2), driver.finish();
    CHECK(driver.fraction() == 1);
    std::puts("ok");
}
'''


def need(cond, what):
    if not cond:
        raise SystemExit(what)


def check_source():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    run = block(draw, "bool prepare_run(void (*progress)(size_t done, size_t total), bool background, bool refresh_states) {")
    need("libraries_later::read(later_path(), warmed).ours" in run and "prepared_for.warmed = 0;" in run,
         "a start with RX_VK_LIBS_LATER off does not make the libraries an earlier preparation left")
    need(run.count("warm_libraries(progress, later)") == 2, "prepare_run does not say which libraries it wants")
    need(run.count("if (!later") == 2, "a preparation that made every library leaves the record of those left")
    warm = block(draw, "bool warm_libraries(void (*progress)(size_t done, size_t total), bool named_only) {")
    need(warm.index("if (!saved) return false;") < warm.index("later_leave("), "the libraries are said done before they are saved")
    build = block(draw, "void later_build(LaterPlay& l, FILE* in, const NvnState& blank, uint64_t key, bool wanted) {")
    need("own_library_cache = l.cache;" in build and "own_library_cache = VK_NULL_HANDLE;" in build,
         "a library built in play does not go into a cache of its own")
    need(build.index("kBegun") < build.index("build_graphics(") < build.index("kDone"),
         "the record does not say which program was being built when the game ended")
    need("&& !own_library_cache;" in draw, "a library built in play sets off play's saves")
    thread = block(draw, "void later_thread(LaterPlay& l, bool first, int share) {")
    need("THREAD_PRIORITY_BELOW_NORMAL" in thread and "!programs_in_load()" in thread, "the libraries' threads are in the game's way")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="libraries-later-") as tmp:
        tmp = Path(tmp)
        flags = ["-std=c++20", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS"]
        subprocess.run([args.cxx, *flags, str(ROOT / "tests/libraries_later_test.cpp"), "-o", str(tmp / "later.exe")], check=True)
        subprocess.run([str(tmp / "later.exe"), str(tmp / "record.bin")], check=True, timeout=60)
        (tmp / "bar.cpp").write_text(BAR, encoding="utf-8")
        subprocess.run([args.cxx, *flags, "-I", str(ROOT / "gpu/vk"), str(tmp / "bar.cpp"), "-o", str(tmp / "bar.exe")], check=True)
        subprocess.run([str(tmp / "bar.exe")], check=True, timeout=60)


if __name__ == "__main__":
    main()
