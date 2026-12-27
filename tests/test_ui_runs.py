"""An unchanged UI frame is appended as it was last drawn (Runs in gpu/vk/vk_ui.cpp, List::append in gpu/vk/vk_paint.cpp),
and is the same list, vertex for vertex, as one drawn in place; a rounded fill has no triangle folded over it. No game or
GPU needed: the functions are cut out of the renderer and compiled with tests/ui_runs_test.cpp.
Run: python3 -I tests/test_ui_runs.py [--cxx g++]
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++")
    args = p.parse_args()
    head, paint, ui = ((ROOT / "gpu/vk" / f).read_text(encoding="utf-8") for f in ("vk_paint.h", "vk_paint.cpp", "vk_ui.cpp"))

    def blocks(text, *marks):
        return "\n".join(block(text, m) for m in marks)

    cuts = {
        "paint_types": between(head, "struct Vec2 {", "\nclass Font;"),
        "paint_list_head": between(head, "class List {", "\n    // ---- shapes:"),
        "paint_list": blocks(paint, "bool same(", "void List::reset(", "void List::header(", "void List::PushTexture(",
                             "void List::PopTexture(", "void List::PrimReserve("),
        "paint_convex": block(paint, "void List::AddConvexPolyFilled("),
        "mask_paint": blocks(paint, "void List::AddImage(", "void shade_linear_uv("),
        "paint_append": blocks(paint, "void List::PushClipRect(", "void List::PopClipRect(", "void List::AddGradient(",
                               "void List::append("),
        "ui_round_fill": between(ui, "struct Pt {", "Pt lerp(") + blocks(ui, "int arc_segments(", "void round_rect(")
        + "\n" + between(ui, "Vec2 iv(", "/// A convex polygon of the texture"),
        "mask_geometry": blocks(ui, "Pt lerp(", "void clip_poly(", "void box_poly(", "Col col_of(", "void image_poly("),
        "ui_runs": between(ui, "struct Run {", "Runs runs;"),
    }
    with tempfile.TemporaryDirectory(prefix="ui-runs-") as tmp:
        for name, text in cuts.items():
            (Path(tmp) / (name + ".inc")).write_text(text + "\n", encoding="utf-8")
        exe = Path(tmp) / ("fixture.exe" if sys.platform == "win32" else "fixture")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Wno-unused-function", "-I", tmp,
                        "-I", str(ROOT / "gpu/vk"), str(ROOT / "tests/ui_runs_test.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
    print("PASS: an unchanged UI frame is appended as it was drawn")


if __name__ == "__main__":
    main()
