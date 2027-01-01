"""How much of the texture table a present walks while the textures are within the budget, and that what goes still goes (issue 42).

The table only grows while the game is played: 5,000 textures after the load, 15,000 after 20 minutes. Three things in vk_texture.cpp
went through all of it: the eviction's pass at every tenth present, which put them in order first, though within the budget no order is
needed; the dead targets' sweep at the presents between, to take one out; and drawn_others. 6 ms a present and 32 ms at every tenth on
a Core i7-10700K.

This cuts the pass's choice (texture_frame, from its list to the end of its loop), dead_targets_sweep and drawn_others out of the source,
builds tests/test_texture_table_walks.cpp around them with a table that counts its steps, and plays 15,000 textures through 1,200 presents
with a dead target at each. The steps a present must not come near the table's size; a dead target goes at once, a target drawn over
after 120 presents, a texture from memory whose storage a target took within 120 more, and nothing else; over the budget the oldest of
those used once go first. No GPU or game.

    python -I -B tests/test_texture_table_walks.py [--cxx g++]
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import between, block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

# (the pass's list: as it is, and as it was when this was written, so that the test also runs on the source before the fix)
STARTS = ("    struct Aged { uint64_t last; Texture* tex; uint8_t visited; };\n", "    std::vector<std::pair<uint64_t, Texture*>> order;\n")
END = "    {   // (longshot) nor one whose storage another image was drawn into after its own last drawing"   # (what follows the loop)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++", help="C++ compiler")
    a = p.parse_args()
    cxx = shutil.which(a.cxx)
    if not cxx:
        raise SystemExit("test_texture_table_walks: no C++ compiler %r (pass --cxx)" % a.cxx)
    src = (ROOT / "gpu" / "vk" / "vk_texture.cpp").read_text(encoding="utf-8")
    start = next((s for s in STARTS if s in src), None)
    if not start:
        raise SystemExit("test_texture_table_walks: the pass's list is not where it was in vk_texture.cpp")
    cuts = {
        "LISTS": between(src, "std::vector<Texture*> rendered_targets;", "uint64_t frame_no = 1;"),
        "SWEEP": block(src, "void dead_targets_sweep(uint64_t completed)"),
        "OTHERS": block(src, "std::vector<uint64_t> drawn_others(const std::vector<const Texture*>& ts)"),
        "PASS": between(src, start, END),
    }
    with tempfile.TemporaryDirectory(prefix="texture-walks-") as temp:
        d = Path(temp)
        args = ["-DGPU_LIST=%d" % ("std::vector<Texture*> gpu_textures;" in src)]
        for name, text in cuts.items():
            (d / (name.lower() + ".inc")).write_text(text, encoding="utf-8")
            args.append('-D%s="%s"' % (name, (d / (name.lower() + ".inc")).as_posix()))
        exe = d / "walks.exe"
        subprocess.run([cxx, "-std=c++20", "-O1", "-w", *args, str(ROOT / "tests" / "test_texture_table_walks.cpp"), "-o", str(exe)], check=True)
        result = subprocess.run([str(exe)], capture_output=True, text=True)
        print(result.stdout, end="")
        if result.returncode:
            raise SystemExit("test_texture_table_walks: failed")


if __name__ == "__main__":
    main()
