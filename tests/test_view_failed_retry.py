"""A texture slot whose image or view could not be made (for want of memory, or its upload put off) is looked up again: the next
frame, then after 2, 4 and up to 256 frames. texture_view_of (gpu/vk/vk_draw.cpp) kept "none" until some texture went or the slot
was registered again, and the descriptor memo kept the dummy as long: a texture missing for minutes in a calm scene. A slot that
is not registered is not asked again. texture_view_of is cut out of the source and run over test_flat_map.py's stubs.

python -I -B tests/test_view_failed_retry.py --cxx clang++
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
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main() {
    const auto look = [](uint32_t slot) { return texture_view_of(slot, VK_IMAGE_VIEW_TYPE_2D, ViewUse::Sample); };
    for (int kind = 0; kind < 2; kind++) {   // (no image; an image and no view)
        const uint32_t slot = 5 + (uint32_t)kind;
        (kind ? no_view : no_image) = true;
        tries = 0;
        CHECK(!look(slot) && last_view_failed && tries == 1);
        CHECK(!look(slot) && last_view_failed && tries == 1);   // (once a frame, though the try itself let a texture go)
        frame_no++;
        CHECK(!look(slot) && tries == 2);
        frame_no++;
        CHECK(!look(slot) && tries == 2);   // (the second wait is two frames)
        no_image = no_view = false;
        frame_no++;
        CHECK(look(slot) && !last_view_failed && tries == 3);
        frame_no += 1000;
        CHECK(look(slot) && tries == 3);   // (made: kept)
    }
    no_image = true, tries = 0;
    for (int f = 0; f < 10000; f++) frame_no++, look(7);
    CHECK(tries > 30 && tries < 60);   // (never made: about once in 256 frames)
    no_image = false, tries = 0;
    CHECK(!look(17) && !last_view_failed);   // (texture_of's stub: 17 is not registered)
    const std::string asked = trace;
    frame_no += 1000;
    CHECK(!look(17) && trace == asked && !tries);
    puts("right");
}
'''


def replaced(text, old, new):
    if text.count(old) != 1:
        raise SystemExit(f"test_flat_map.py's stubs changed: {old!r}: update this check")
    return text.replace(old, new)


def harness():
    draw = (VK / "vk_draw.cpp").read_text(encoding="utf-8")
    kept = "(raw_view != VK_NULL_HANDLE || (tex == nullptr && !last_view_failed)) &&"
    if draw.count("tex_desc_memo::store(") != 2 or draw.count(kept) != 2:
        raise SystemExit("vk_draw.cpp: the descriptor memo must not keep the dummy of a slot whose texture could not be made")
    hit = cut(draw, "struct HandleHit {", "TLS_OBJECT(handle_hits,")
    view_of = cut(draw, "VkImageView texture_view_of(", "/// A uniform buffer's descriptor range")
    stubs = replaced(STUBS, "uint64_t frame_no = 1;", "uint64_t frame_no = 1;\nbool no_image = false, no_view = false;\nint tries = 0;")
    stubs = replaced(stubs, "    if (id % 13 == 0) return nullptr;", "    tries++;\n    if (no_image) return destroy_gen++, nullptr;")
    stubs = replaced(stubs, "    if ((tex->id + (int)want) % 11 == 0) return VK_NULL_HANDLE;", "    if (no_view) return VK_NULL_HANDLE;")
    stubs = replaced(stubs, "    return (id + since + now) % 3 != 0;", "    return true;")
    return (stubs + "VkFormat last_view_format = VK_FORMAT_UNDEFINED;\n" + hit +
            "inline FlatMap<uint64_t, HandleHit>& handle_hits() { static FlatMap<uint64_t, HandleHit> m; return m; }\n" + view_of + MAIN)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cxx", default=shutil.which("clang++") or shutil.which("g++"))
    args = parser.parse_args()
    source = harness()
    if not args.cxx:
        print("SKIP: no C++ compiler")
        return
    with tempfile.TemporaryDirectory(prefix="longshot-view-retry-") as tmp:
        src = Path(tmp) / "view_retry_test.cpp"
        exe = Path(tmp) / "view_retry_test.exe"
        src.write_text(source, encoding="utf-8")
        build = subprocess.run([args.cxx, "-std=c++20", "-O1", "-I", str(VK), str(src), "-o", str(exe)], text=True, capture_output=True)
        if build.returncode:
            raise SystemExit(build.stderr[-4000:])
        run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=60)
        if run.returncode or run.stdout.strip() != "right":
            raise SystemExit(run.stderr or run.stdout or f"exit {run.returncode}")
    print("PASS: a texture that could not be made is tried again after a bounded wait, one not registered is not")


if __name__ == "__main__":
    main()
