"""A texture the GPU drew and the game reads, or remaps, in pieces is right in every piece (gpu/vk/flush_left.h, vk_texture.cpp;
no game or GPU).

Its texels are only in its image until a flush puts them into memory, and a flush is asked for a range. One of a part took the
whole texture off the list of those to be flushed, so the rest never went in. After Longshot's
gpu/vk/tests/texture/write_texels_guest.cpp (8a543ac30), all cut from vk_texture.cpp:

1. texture_flush_to_guest and the list (vw_note, vw_forget, vw_list, texture_gpu_written_in), with the copy itself a model that
   writes a byte for each texture into a made-up memory: what a flush left stays listed and goes in with the next, once and with
   one read-back; what the GPU did not give is asked for again; a texture drawn again is to be written whole; the memory is its
   content only once all of it is in; of two textures over each other the one drawn last is what the memory holds.
2. flush_finish on a linear texture, its copy a buffer: only the ranges asked for are written, none beside them, and the pages
   the CPU wrote since keep its bytes and are told.

Each way to get it wrong (MUTANTS) fails.

python -I -B tests/test_flush_parts.py [--cxx clang++]
"""
import argparse
import concurrent.futures
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves this folder off the path)
from srccut import between, block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]
ROOT = Path(__file__).resolve().parents[1]

HEAD = r"""
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <span>
#include <tuple>
#include <vector>
#include "flush_left.h"
#include "page_marks.h"
#include "shared_page.h"
#include "drawn_writeback.h"
using mkwvk::FlushLeft;
using mkwvk::PageMarks;
using Ranges = std::vector<std::pair<uint64_t, uint64_t>>;
static int failures;
#define CHECK(...) do { if (!(__VA_ARGS__)) std::printf("FAIL line %d: %s\n", __LINE__, #__VA_ARGS__), failures++; } while (0)
template <class... A> static void logf(const char*, A...) {}
"""

LIST = HEAD + r"""
struct Texture {
    uint64_t gpu = 0, guest_size = 0, upload_gen = 0, last_written = 0, gpu_gen = 0, gpu_draw_value = 0;
    uint32_t id = 0;
    bool vw_listed = false, gpu_written = false, uploaded = false;
    FlushLeft vw_left;
};
static std::map<int, std::unique_ptr<Texture>> textures;
static void retire_cancel_remapped(uint64_t, uint64_t) {}
static bool flushable(const Texture&) { return true; }
static bool texture_gpu_written_ever(uint64_t, uint64_t) { return true; }   // (tests/test_invalidate_quick.py)
static uint64_t mem_gen = 5;
static uint64_t memory_generation() { return mem_gen; }
static void watch_tex(Texture*, const char*) {}
static bool memory_verify_on() { return false; }
static void verify_uploaded(const Texture&) {}
@LIST@
@IN@
enum class Flushed { No, Part, Kept, All };
static Flushed gives = Flushed::All;
static Ranges copied;     // (what the flushes asked for)
static int submits = 0;   // (and their read-backs, each with a wait)
static uint8_t memory[0x20000];   // (from 0x10000; the id of the texture whose texels are there)
static Flushed flush_texture(Texture& t, const std::vector<FlushLeft::Range>& ranges) {
    submits++;
    for (const auto& [a, b] : ranges) {
        copied.push_back({a, b});
        if (gives != Flushed::No) std::memset(memory + (a - 0x10000), (int)t.id, b - a);
    }
    return gives;
}
@FLUSH@
static void draw(Texture& t) { t.gpu_written = true, vw_note(t); }
static Texture* add(int id, uint64_t gpu, uint64_t size) {   // (drawn by the GPU, and listed)
    Texture* t = (textures[id] = std::make_unique<Texture>()).get();
    t->gpu = gpu, t->guest_size = size, t->id = (uint32_t)id, draw(*t);
    return t;
}
static void clear() {
    textures.clear(), vw.clear(), copied.clear(), gives = Flushed::All, mem_gen = 5, submits = 0;
    std::memset(memory, 0, sizeof memory);
}
// a CPU write counts for a texture that is its memory's: not gpu_written, its page's generation past upload_gen
static bool seen(const Texture& t, uint64_t written_at) { return !t.gpu_written && t.uploaded && written_at > t.upload_gen; }

static void rest_stays() {   // a small texture read over a larger drawn one leaves the rest of the larger to be read
    clear();
    const Texture* large = add(1, 0x10000, 0x8000);
    add(2, 0x12000, 0x1000);
    CHECK(texture_flush_to_guest(0x12000, 0x1000) == 2);
    CHECK(large->gpu_written && texture_gpu_written_in(0x10000, 0x8000) && !texture_gpu_written_in(0x12000, 0x1000));
    copied.clear();
    CHECK(texture_flush_to_guest(0x10000, 0x8000) == 1);
    CHECK(copied == Ranges{{0x10000, 0x12000}, {0x13000, 0x18000}});   // (not again what may be another's by now)
    CHECK(!large->gpu_written && vw.empty());
    CHECK(memory[0x1fff] == 1 && memory[0x2000] == 2 && memory[0x2fff] == 2 && memory[0x3000] == 1);
}
static void same_start() {   // a texture at the same start that a flush did not reach stays listed
    clear();
    add(1, 0x10000, 0x8000), add(2, 0x10000, 0x1000);
    CHECK(texture_flush_to_guest(0x14000, 0x1000) == 1);
    CHECK(texture_gpu_written_in(0x10000, 0x1000));
    copied.clear();
    CHECK(texture_flush_to_guest(0x10000, 0x1000) == 2);
    CHECK(copied == Ranges{{0x10000, 0x11000}, {0x10000, 0x11000}});
    Texture* third = add(3, 0x10000, 0x1000);
    vw_forget(*third), third->vw_listed = false;   // (one destroyed)
    CHECK(!texture_gpu_written_in(0x10000, 0x1000) && texture_gpu_written_in(0x11000, 0x1000));
}
static void not_given() {   // one the GPU did not give in time is asked for again, one with no memory is not
    clear();
    const Texture* a = add(1, 0x10000, 0x4000);
    gives = Flushed::No;
    CHECK(texture_flush_to_guest(0x10000, 0x4000) == 0);
    CHECK(a->gpu_written && texture_gpu_written_in(0x10000, 0x4000));
    gives = Flushed::Part;
    CHECK(texture_flush_to_guest(0x10000, 0x4000) == 0);
    CHECK(a->gpu_written && vw.empty());
}
static void halves(bool second_first, bool a_miss) {   // read in halves, its memory is its content as after one read of all
    clear();
    Texture* a = add(1, 0x10000, 0x8000);
    uint64_t first = 0x10000, second = 0x14000;
    if (second_first) std::swap(first, second);
    CHECK(texture_flush_to_guest(first, 0x4000) == 1);
    CHECK(a->gpu_written);   // (the other half is only in the image)
    mem_gen = 6;             // (the CPU writes the half that is out)
    if (a_miss) {
        gives = Flushed::No;
        CHECK(texture_flush_to_guest(second, 0x4000) == 0);
        CHECK(a->gpu_written && texture_gpu_written_in(second, 0x4000));
        gives = Flushed::All;
    }
    mem_gen = 7;
    CHECK(texture_flush_to_guest(second, 0x4000) == 1);
    CHECK(vw.empty() && seen(*a, 6) && seen(*a, 8));   // (that write between them, and one from here on)
    draw(*a), copied.clear(), mem_gen = 9;
    CHECK(texture_gpu_written_in(first, 0x4000));
    CHECK(texture_flush_to_guest(0x10000, 0x8000) == 1);
    CHECK(copied == Ranges{{0x10000, 0x18000}});
    CHECK(vw.empty() && !seen(*a, 9) && seen(*a, 10));   // (its own content is not the CPU's)
}
static void not_all_in(Flushed what, bool in_first) {   // texels that did not go in keep the image as the content until the next drawing
    clear();
    Texture* a = add(1, 0x10000, 0x8000);
    gives = in_first ? what : Flushed::All;
    texture_flush_to_guest(0x10000, 0x4000);
    gives = in_first ? Flushed::All : what;
    texture_flush_to_guest(0x14000, 0x4000);
    CHECK(a->gpu_written && vw.empty());
    submits = 0, gives = Flushed::All;
    CHECK(texture_flush_to_guest(0x10000, 0x8000) == 0 && submits == 0 && a->gpu_written);   // (nothing is left to write)
    draw(*a);
    CHECK(texture_flush_to_guest(0x10000, 0x8000) == 1 && !a->gpu_written);
}
static void at_once_kept() {   // one flush of all of it ends as it always did, the CPU's pages kept
    clear();
    const Texture* a = add(1, 0x10000, 0x8000);
    gives = Flushed::Kept;
    CHECK(texture_flush_to_guest(0x10000, 0x8000) == 1 && !a->gpu_written && vw.empty());
}
static void every_other_page() {
    clear();
    const Texture* a = add(1, 0x10000, 0x10000);
    for (uint64_t p = 0; p < 16; p += 2) CHECK(texture_flush_to_guest(0x10000 + (p << 12), 0x1000) == 1);
    CHECK(submits == 8);
    submits = 0, copied.clear();
    CHECK(texture_flush_to_guest(0x10000, 0x10000) == 1);
    CHECK(submits == 1 && copied.size() == 8 && copied[0] == std::pair<uint64_t, uint64_t>{0x11000, 0x12000});
    CHECK(!a->gpu_written);
}
static void drawn_again() {
    clear();
    Texture* a = add(1, 0x10000, 0x4000);
    texture_flush_to_guest(0x10000, 0x1000);
    draw(*a);
    CHECK(texture_gpu_written_in(0x10000, 0x1000));
    copied.clear();
    texture_flush_to_guest(0x10000, 0x4000);
    CHECK(copied == Ranges{{0x10000, 0x14000}});
    draw(*a), vw_forget(*a);
    CHECK(vw.empty());
}
static void last_drawn_last() {   // two over each other: the memory holds the one drawn last, whatever their order in the cache
    for (const int newer : {1, 2}) {
        for (int by = 0; by < 3; by++) {
            clear();
            add(1, 0x10000, 0x4000), add(2, 0x10000, 0x4000);
            Texture& n = *textures[newer];
            (by == 0 ? n.last_written : by == 1 ? n.gpu_gen : n.gpu_draw_value) = 3;
            CHECK(texture_flush_to_guest(0x10000, 0x4000) == 2);
            CHECK(memory[0] == newer && memory[0x3fff] == newer);
        }
    }
}
int main() {
    rest_stays(), same_start(), not_given();
    for (const bool second : {false, true}) halves(second, false), halves(second, true);
    for (const Flushed what : {Flushed::Part, Flushed::Kept}) not_all_in(what, false), not_all_in(what, true);
    at_once_kept(), every_other_page(), drawn_again(), last_drawn_last();
    if (!failures) std::puts("PASS: what a flush of a part leaves of a texture goes in with the next");
    return failures != 0;
}
"""

FINISH = HEAD + r"""
struct LevelGeo { uint32_t w = 0, h = 0, d = 1, tw = 0, th = 0, td = 1, tile_h = 0, tile_d = 0; uint64_t offset = 0, swizzled = 0; };
struct Desc { uint32_t stride = 0; bool nx_gob = false; };
struct Texture {
    uint64_t gpu = 0, guest_size = 0, gpu_gen = 0, written_back_hash = 0;
    uint32_t id = 0, width = 64, height = 0;
    int nvn_format = 0, bpb = 4;
    bool writeback_each = false;
    std::vector<uint8_t> drawn_over;
    Desc d;
    struct { uint64_t layer_size = 0; } L;
};
using VkBuffer = int*; using VmaAllocation = int*;
#define VK_NULL_HANDLE nullptr
static bool nvn_tex_is_linear(const Desc*) { return true; }
static bool env_on(const char*) { return false; }
static void drawn_cpu_note(const Texture&, const char*) {}
static void invalidate_mapped(VmaAllocation, uint64_t) {}
static void destroy_buffer(VkBuffer, VmaAllocation) {}
constexpr uint64_t kBase = 0x10000;
static uint8_t memory[0x4000];
static uint64_t unmapped = ~0ull;   // (a page with no memory)
static Ranges cpu_pages;            // (offsets from the texture: what memory_written_runs knows of)
static void memory_written_runs(uint64_t, uint64_t, uint64_t, Ranges& out) { out = cpu_pages; }
struct Host {
    bool gpu_read(uint64_t gpu, void* p, uint64_t n) const { return std::memcpy(p, memory + (gpu - kBase), n), true; }
    uint32_t tex_linear_stride(const Desc*) const { return 256; }
};
static const Host the_host;
static const Host* host = &the_host;
static int guest_cpu_write(uint64_t gpu, const void* p, uint64_t n) {
    if ((gpu & ~4095ull) == unmapped) return 0;
    std::memcpy(memory + (gpu - kBase), p, n);
    return 1;
}
static bool guest_swap(uint64_t, const uint8_t*, const uint8_t*, uint64_t, uint8_t* = nullptr, const uint8_t* = nullptr) { return true; }
namespace texdecode { template <class... A> static bool swizzle(A...) { return false; } }
static void texdecode_refused(const char*, const char*) {}
@STRUCT@;
@FINISH@
/// The bytes of memory that a flush of `only` (or of the clip) wrote: the drawn texels are 7, what was there 1
static bool wrote(const Ranges& only, uint64_t lo, uint64_t hi, const Ranges& want, bool ok = true, uint64_t kept = 0) {
    std::memset(memory, 1, sizeof memory);
    static std::vector<uint8_t> image(sizeof memory, 7);
    Texture t;
    t.gpu = kBase, t.guest_size = sizeof memory, t.height = (uint32_t)(sizeof memory / 256), t.L.layer_size = sizeof memory;
    Flush f{&t, lo, hi};
    f.only = only;
    LevelGeo g;
    g.w = g.tw = 64, g.h = g.th = t.height;
    f.parts.push_back({0, 0, 0, sizeof memory, g});
    f.total = sizeof memory, f.map = image.data(), f.ok = true;
    bool right = flush_finish(f, true) == ok && f.kept == kept;
    for (uint64_t i = 0; i < sizeof memory; i++) {
        bool in = false;
        for (const auto& [a, b] : want) in |= kBase + i >= a && kBase + i < b;
        right &= memory[i] == (in ? 7 : 1);
    }
    return right;
}
int main() {
    const uint64_t end = kBase + sizeof memory;
    CHECK(wrote({}, kBase, end, {{kBase, end}}));
    CHECK(wrote({}, kBase + 0x1010, kBase + 0x1330, {{kBase + 0x1010, kBase + 0x1330}}));
    // (two ranges, each beginning and ending inside a row: nothing between them, before or after)
    const Ranges two{{kBase + 0x810, kBase + 0x1204}, {kBase + 0x3000, kBase + 0x3ffc}};
    CHECK(wrote(two, two[0].first, two[1].second, two));
    // the CPU's page inside a range keeps its bytes, and is told
    cpu_pages = {{0x1000, 0x2000}};
    CHECK(wrote(two, two[0].first, two[1].second, {{kBase + 0x810, kBase + 0x1000}, two[1]}, true, 0x204));
    CHECK(wrote({}, kBase + 0x2000, end, {{kBase + 0x2000, end}}, true, 0));   // (outside what is asked for: not told)
    cpu_pages.clear();
    // a page with no memory: the rest goes in, and the flush says that not all did
    unmapped = kBase + 0x3000;
    CHECK(wrote(two, two[0].first, two[1].second, {two[0]}, false));
    if (!failures) std::puts("PASS: a flush writes the ranges it is asked for alone");
    return failures != 0;
}
"""

# (what is wrong, the piece, from, to): each must fail
MUTANTS = [
    ("what a flush left is off the list", "FLUSH", "        vw_list(*t);\n", ""),
    ("a read-back that did not come taken for written", "FLUSH", "if (f != Flushed::No)\n", ""),
    ("the image stays the content when the last part is written alone", "FLUSH", "if (!t->vw_left.finished()) continue;", "if (!at_once) continue;"),
    ("a texture copied in part no longer the GPU's", "FLUSH", "if (!t->vw_left.finished()) continue;", ""),
    ("a CPU write between two parts not seen", "FLUSH", "more ? t->vw_left.since() : memory_generation()", "memory_generation()"),
    ("texels with no memory taken for written", "FLUSH", "f == Flushed::All || (wrote && at_once)", "true"),
    ("the CPU's pages in a part taken for the texture's", "FLUSH", "f == Flushed::All || (wrote && at_once)", "wrote"),
    ("the textures written in the cache's order", "FLUSH", "std::sort(todo.begin(), todo.end(),", "(void)([](auto, auto, auto) {})(0, 0,"),
    ("a texture drawn again after a flush of a part not listed whole", "LIST", "t.vw_left.reset();", ""),
    ("only what is left asked for, all of it written", "FINISH", "if (f.only.empty()) return write_clip", "return write_clip"),
    ("the CPU's pages not told", "FINISH", "f.kept = kept_cpu;", ""),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    args = parser.parse_args()
    texture = (ROOT / "gpu/vk/vk_texture.cpp").read_text(encoding="utf-8")
    parts = {
        "LIST": "\n".join([between(texture, "constexpr uint64_t kFlushMax", "#ifndef MKWVK_API_VERSION")] + [
            block(texture, head) for head in ("void vw_forget(const Texture& t) {", "void vw_list(", "void vw_note(")]),
        "IN": block(texture, "bool texture_gpu_written_in(uint64_t lo, uint64_t size) {"),
        "FLUSH": block(texture, "int texture_flush_to_guest(uint64_t lo, uint64_t size) {"),
        "STRUCT": block(texture, "struct Flush {"),
        "FINISH": block(texture, "bool flush_finish(Flush& f, bool gpu_ok) {"),
    }

    def run(tmp, name, fixture, pieces):
        for key, code in pieces.items():
            fixture = fixture.replace("@" + key + "@", code)
        src, exe = Path(tmp) / (name + ".cpp"), Path(tmp) / (name + ".exe")
        src.write_text(fixture, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-unused-function",
                        "-Wno-unused-variable", "-Wno-unused-but-set-variable", "-Wno-unused-value", "-Wno-format-security",
                        "-Wno-missing-field-initializers", "-I", str(ROOT / "gpu/vk"), str(src), "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)

    with tempfile.TemporaryDirectory(prefix="flush-parts-") as tmp:
        for name, fixture in (("list", LIST), ("finish", FINISH)):
            done = run(tmp, name, fixture, parts)
            print(done.stdout, end="")
            if done.returncode:
                return 1

        def wrong(i):
            what, key, a, b = MUTANTS[i]
            assert parts[key].count(a) == 1, "the mutant's text is not there once: " + what
            return run(tmp, "mutant%d" % i, FINISH if key == "FINISH" else LIST, {**parts, key: parts[key].replace(a, b)}).returncode

        with concurrent.futures.ThreadPoolExecutor(4) as pool:   # (each is a compile of its own)
            passed = [m[0] for m, code in zip(MUTANTS, pool.map(wrong, range(len(MUTANTS)))) if not code]
        for what in passed:
            print("FAIL: passes with " + what)
        if passed:
            return 1
        print("PASS: %d ways to get it wrong each fail" % len(MUTANTS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
