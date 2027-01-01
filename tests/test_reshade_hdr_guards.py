"""The built-in ReShade presets with Native HDR: a pixel that is no number, or infinite, does not come out black or spread
(game/mods/reshade-presets/reshade/shaders/LongshotColor.fxh GradeInput, GradeOutput; no game or GPU).

The shader's text is compiled as C++ with a float3 of the test's own (tests/reshade_hdr_guards_test.cpp, Longshot's), once for
linear HDR and once for the other outputs. That the real ReShade compiler takes it: tests/test_reshade_fx.py.

python -I -B tests/test_reshade_hdr_guards.py [--cxx clang++]
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    shader = (ROOT / "game/mods/reshade-presets/reshade/shaders/LongshotColor.fxh").read_text(encoding="utf-8")
    shader = shader.replace("#pragma once", "")
    shader = re.sub(r"(\d+\.\d+)(?![\df])", r"\1f", shader)   # (the shader's numbers are floats, C++'s would be doubles)
    shader = re.sub(r"(isnan\(\w+\)) \? (float3\([^)]*\)) : (\w+)", r"select(\1, \2, \3)", shader)   # (a choice for each channel)
    with tempfile.TemporaryDirectory(prefix="reshade-hdr-guards-") as tmp:
        tmp = Path(tmp)
        (tmp / "cut").mkdir()
        (tmp / "cut" / "reshade_hdr_color.inc").write_text(shader, encoding="utf-8")
        exe = tmp / "reshade_hdr_guards.exe"
        subprocess.run([args.cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(tmp),
                        str(ROOT / "tests/reshade_hdr_guards_test.cpp"), "-o", str(exe)], check=True)
        raise SystemExit(subprocess.run([str(exe)], timeout=60).returncode)


if __name__ == "__main__":
    main()
