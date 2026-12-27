"""Game-free (Linux's window code, on any PC): with a launcher's start the window is made hidden and the first frame has it
shown. The frame goes on to the renderer once SDL has shown the window, however long that takes: a Wayland compositor closes
the connection of a game that presents before the window's first configure. host/posix/display_sdl.c's three places are
compiled with stand-ins.

python -I -B tests/test_first_frame_reveal.py [--cc gcc]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = Path(__file__).resolve().parents[1]


def between(text, start, end):
    assert text.count(start) == 1, start
    i = text.index(start)
    return text[i:text.index(end, i)]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cc", default="gcc")
    a = p.parse_args()
    display = (ROOT / "host/posix/display_sdl.c").read_text(encoding="utf-8")
    fixture = (ROOT / "tests/first_frame_reveal_test.c").read_text(encoding="utf-8")
    for mark, code in [
            ("/* FIRST_FRAME */", between(display, "static int launcher_window;", "/* (longshot, tests) the control bridge's pointer")),
            ("/* START */", between(display, "    gm_mouse_init();   /* establish the point", "    CloseHandle(CreateThread(NULL, 0, renderer_main")),
            ("/* TURN */", block(display, "        if (__atomic_load_n(&launcher_window, __ATOMIC_ACQUIRE) == 2) {"))]:
        assert fixture.count(mark) == 1
        fixture = fixture.replace(mark, code)
    with tempfile.TemporaryDirectory(prefix="first-frame-reveal-") as temp:
        c, exe = Path(temp) / "fixture.c", Path(temp) / "fixture.exe"
        c.write_text(fixture, encoding="utf-8")
        subprocess.run([a.cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True, timeout=30)


if __name__ == "__main__":
    main()
