"""The menu's focus mark stays where the keys left it while the window changes under a still mouse (Fullscreen turned on
from its own row). No game or GPU needed: pointer_still and pointer_flags of gpu/vk/vk_ui.cpp, compiled alone.

The host counts the cursor's moves on the screen (MkwVkPointer.moves: tests/test_display_pointer.py has that part); what
the UI does with the flag is game-ui's own test. From Longshot's gpu/vk/tests/menu/ui_keys.cpp (#3905).
Run: python3 -I tests/test_ui_pointer_still.py [--cxx g++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

PREFIX = r'''
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum : uint32_t { MKW_UI_IN_POINTER_IN = 2, MKW_UI_IN_POINTER_STILL = 1024 };
'''

FIXTURE = r'''
int main() {
    CHECK(!pointer_still(7));   // (the first read)
    CHECK(pointer_still(7));
    CHECK(!pointer_still(8));
    CHECK(pointer_still(8));
    CHECK(!pointer_still(0));   // (a host that does not count them: never said to be still)
    CHECK(!pointer_still(0));
    // (a mouse left out of the window that leaves fullscreen is still, until it moves)
    const uint32_t in = MKW_UI_IN_POINTER_IN, still = MKW_UI_IN_POINTER_STILL;
    CHECK(pointer_flags(true, 20) == in);
    CHECK(pointer_flags(true, 20) == (in | still));
    CHECK(pointer_flags(false, 20) == still);
    CHECK(pointer_flags(true, 20) == (in | still));
    CHECK(pointer_flags(false, 21) == 0);   // (moved out by the player)
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++")
    args = p.parse_args()
    ui = (ROOT / "gpu/vk/vk_ui.cpp").read_text(encoding="utf-8")
    tick = block(ui, "void ui_tick()")
    assert "if (!pop_ptr) in.flags |= pointer_flags(in_game, ptr.moves);" in tick, "ui_tick says whether the mouse is still"
    fn = "".join(block(ui, sig) + "\n" for sig in (
        "static bool pointer_still(uint32_t moves)", "static uint32_t pointer_flags(bool inside, uint32_t moves)"))
    with tempfile.TemporaryDirectory(prefix="ui-pointer-still-") as tmp:
        src = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / ("fixture.exe" if sys.platform == "win32" else "fixture")
        src.write_text(PREFIX + fn + FIXTURE, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++17", "-Wall", "-Wextra", str(src), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: a window that changes under a still mouse is no move of the mouse")


if __name__ == "__main__":
    main()
