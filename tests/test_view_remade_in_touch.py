"""A texture whose image is made again by the once-a-submission look texture_view_of (gpu/vk/vk_draw.cpp) takes at it (an ASTC
texture kept as BC1 or BC5 whose new blocks need BC3: bc_remake) is handed out with a view of its new image. The old image's
view was returned once, and the descriptor memo kept it under the generation it read after that: every later draw of the slot
sampled an image about to be destroyed. texture_view_of is cut out of the source and run over test_flat_map.py's stubs.

python -I -B tests/test_view_remade_in_touch.py --cxx clang++
"""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_flat_map import STUBS, VK, cut  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

MAIN = r'''
int main() {
    const auto look = [](Texture** t) { return texture_view_of(5, VK_IMAGE_VIEW_TYPE_2D, ViewUse::Sample, VK_FORMAT_UNDEFINED, t); };
    Texture* tex = nullptr;
    const VkImageView before = look(&tex);
    if (!before || !tex || look(&tex) != before) { fprintf(stderr, "not kept while nothing changed\n"); return 1; }
    epoch++, gone_in_touch = 9;   // (another texture went during the touch: this view stands)
    if (look(&tex) != before) { fprintf(stderr, "resolved again though another texture went\n"); return 1; }
    epoch++, gone_in_touch = tex->id;   // (its own image made again)
    const VkImageView after = look(&tex);
    if (after == before || !after) { fprintf(stderr, "the old image's view was handed out\n"); return 1; }
    if (look(&tex) != after) { fprintf(stderr, "the new view was not kept\n"); return 1; }
    puts("right");
}
'''


def replaced(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"test_flat_map.py's stubs changed: {old!r}: update this check")
    return text.replace(old, new)


def harness():
    draw = (VK / "vk_draw.cpp").read_text(encoding="utf-8")
    hit = cut(draw, "struct HandleHit {", "TLS_OBJECT(handle_hits,")
    view_of = cut(draw, "VkImageView texture_view_of(", "/// A uniform buffer's descriptor range")
    stubs = replaced(STUBS, "    return (id + since + now) % 3 != 0;", "    return gone_id != id || gone_at <= since || gone_at > now;")
    stubs = replaced(stubs, "    return (t->id + epoch) % 3 != 0;", "    return false;")
    stubs = replaced(stubs, "uint32_t epoch = 1;", "uint32_t epoch = 1, gone_in_touch = 0, gone_id = 0;\nuint64_t gone_at = 0;")
    stubs = replaced(stubs, 'void texture_touch(Texture* t, bool sampling) { note("touch", (uint64_t)t->id, sampling); }',
                     "void texture_touch(Texture*, bool) {\n"
                     "    if (gone_in_touch) gone_id = gone_in_touch, gone_at = ++destroy_gen, gone_in_touch = 0;\n}")
    return (stubs + "VkFormat last_view_format = VK_FORMAT_UNDEFINED;\n" + hit +
            "inline FlatMap<uint64_t, HandleHit>& handle_hits() { static FlatMap<uint64_t, HandleHit> m; return m; }\n" + view_of + MAIN)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cxx", default=shutil.which("clang++") or shutil.which("g++"))
    args = parser.parse_args()
    if not args.cxx:
        print("SKIP: no C++ compiler")
        return
    with tempfile.TemporaryDirectory(prefix="longshot-view-remade-") as tmp:
        src = Path(tmp) / "view_remade_test.cpp"
        exe = Path(tmp) / "view_remade_test.exe"
        src.write_text(harness(), encoding="utf-8")
        build = subprocess.run([args.cxx, "-std=c++20", "-O1", "-I", str(VK), str(src), "-o", str(exe)], text=True, capture_output=True)
        if build.returncode:
            raise SystemExit(build.stderr[-4000:])
        run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=60)
        if run.returncode or run.stdout.strip() != "right":
            raise SystemExit(run.stderr or run.stdout or f"exit {run.returncode}")
    print("PASS: a texture whose image is made again as it is looked at gives a view of the new image")


if __name__ == "__main__":
    main()
