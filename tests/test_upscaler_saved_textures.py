"""The upscalers and frame generation refuse the scene's saved depth or colour only when that texture itself went.

The chain keeps the scene's depth texture from the scene's draws to the place the upscaler runs at, with the texture
generation of then. The guards compared that with the generation now, which moves whenever any texture at all is
destroyed: while the game streams, a texture evicted in between left that frame without FSR 3.1 ("the scene depth may be
gone"), its reactive mask or its made frame. They ask for the texture's own id now (texture_saved_stands, after Longshot
320a5fa25, its test per_id_tombstone.cpp; RX_VK_SCENE_EXACT_STALE=0: as before).

1. The real gone_note, texture_still_resolved and texture_saved_stands of gpu/vk/vk_texture.cpp: another texture's going
   leaves a saved one standing; its own going, every texture's going, no id, or a generation further back than the log
   holds do not. With the switch off any going does.
2. The real give_camera (TotK's camera handed to FSR 3.1's frame interpolation) and the guard of prepare, from
   gpu/vk/vk_fsr3_inputs.cpp: the depth it is given stands and falls by its own id. note_scene_draw saves the id too.
3. Every guard of a saved texture in vk_temporal.cpp, vk_fsr3_inputs.cpp and vk_reactive.cpp asks this way, and every save
   takes the id with the generation.

    python -I -B tests/test_upscaler_saved_textures.py --cxx <compiler>
"""
RUN_ALL_ARGS = ["--cxx", "{cxx}"]

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from compiler_command import parse_compiler  # noqa: E402
from srccut import between, block  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu/vk"

PREFIX = r'''
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
static bool g_exact = true;
static bool env_on_or(const char* name, int unset) {
    if (std::strcmp(name, "RX_VK_SCENE_EXACT_STALE") || !unset) { std::fprintf(stderr, "FAIL: the switch is %s, unset %d\n", name, unset); std::exit(1); }
    return g_exact;
}
static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); } } while (0)
struct Texture { uint32_t id = 0; };
static uint64_t frame_no = 10;
static uint64_t texture_frame_no() { return frame_no; }
'''

MIDDLE = r'''
uint64_t texture_destroy_generation() { return destroy_gen; }
'''

STATE = r'''
struct State { std::mutex mu; Camera cam; };
static State the_state;
static State& st() { return the_state; }
static const char* why = nullptr;
static bool fail(const char* reason) { why = reason; return false; }
static bool guard() {
    const Camera cam = the_state.cam;
    why = nullptr;
'''

MAIN = r'''
    return true;
}
static void give(Texture* depth, uint32_t id) {
    const float m[16]{}, jitter[2]{};
    give_camera(m, m, jitter, 1280, 720, depth, id, texture_destroy_generation());
}
int main(int argc, char**) {
    g_exact = argc == 1;
    Texture depth{42};
    const uint64_t saved = destroy_gen;
    CHECK(texture_saved_stands(42, saved));
    give(&depth, depth.id);
    CHECK(guard());
    gone_note(7);   // (another texture)
    CHECK(texture_saved_stands(42, saved) == g_exact);
    CHECK(guard() == g_exact);
    if (!g_exact) {
        CHECK(why && !std::strcmp(why, "the scene depth may be gone"));
        std::printf("saved textures, the switch off: %d checks, %d failures\n", checks, failures);
        return failures ? 1 : 0;
    }
    CHECK(!texture_saved_stands(7, saved));
    CHECK(!texture_saved_stands(0, saved) && !texture_saved_stands(0, destroy_gen));   // (nothing was saved)
    gone_note(42);  // (the saved one)
    CHECK(!texture_saved_stands(42, saved));
    CHECK(!guard() && why && !std::strcmp(why, "the scene depth may be gone"));
    // every texture's views stale at once
    const uint64_t before = destroy_gen;
    give(&depth, depth.id);
    CHECK(guard());
    gone_note(kGoneAll);
    CHECK(!texture_saved_stands(42, before) && texture_saved_stands(42, destroy_gen));
    CHECK(!guard());
    // further back than the log holds
    const uint64_t old = destroy_gen;
    for (uint32_t i = 0; i < kGoneLog; i++) gone_note(1000000u + i);
    CHECK(!texture_saved_stands(42, old));
    std::printf("saved textures: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
'''


def need(ok, why):
    if not ok:
        raise SystemExit("FAIL: " + why)


def sources(texts):
    for name, guards in (("vk_temporal.cpp", 5), ("vk_fsr3_inputs.cpp", 1), ("vk_reactive.cpp", 1)):
        text = texts[name]
        for old in re.findall(r"\w+\.(?:depth|scene)_gen [!=]= texture_destroy_generation\(\)", text):
            raise SystemExit("FAIL: %s: %s: a frame is refused when any texture goes" % (name, old))
        found = re.findall(r"!texture_saved_stands\((\w+)\.(\w+)_id, \1\.\2_gen\)", text)
        need(len(found) == guards, "%s: %d guards of a saved texture, %d expected" % (name, len(found), guards))
        for m in re.finditer(r"^.*\b(\w+)\.(depth|scene)_gen = .*$", text, re.M):
            before = text[:m.end()].rsplit("\n", 3)
            need("%s.%s_id = " % (m.group(1), m.group(2)) in "\n".join(before[-3:]),
                 "%s: the generation is saved without the texture's id: %s" % (name, m.group(0).strip()))
    need(re.search(r"give_camera\([^;]*cam\.depth, cam\.depth_id,\s*cam\.depth_gen\);", texts["vk_temporal.cpp"]),
         "FSR 3.1's frame interpolation is given TotK's camera without the depth's id")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    texts = {n: (VK / n).read_text(encoding="utf-8")
             for n in ("vk_temporal.cpp", "vk_fsr3_inputs.cpp", "vk_reactive.cpp", "vk_texture.cpp")}
    sources(texts)
    texture, inputs = texts["vk_texture.cpp"], texts["vk_fsr3_inputs.cpp"]
    code = "".join([
        PREFIX,
        between(texture, "std::atomic<uint64_t> destroy_gen{1};", "void gone_note(uint32_t id) {"),
        block(texture, "void gone_note(uint32_t id) {"),
        MIDDLE,
        block(texture, "bool texture_still_resolved(uint32_t id, uint64_t since, uint64_t now) {"),
        "\n",
        block(texture, "bool texture_saved_stands(uint32_t id, uint64_t since) {"),
        "\n",
        block(inputs, "struct Camera {"), ";",
        STATE,
        between(inputs, '    if (!texture_saved_stands(cam.depth_id', "    const uint32_t rw = in->width"),
        MAIN.replace("    return true;\n}\n", "    return true;\n}\n" + block(inputs, "void give_camera(") + "\n", 1),
    ])
    with tempfile.TemporaryDirectory(prefix="saved-textures-") as tmp:
        cpp = Path(tmp) / "saved.cpp"
        exe = Path(tmp) / ("saved.exe" if os.name == "nt" else "saved")
        cpp.write_text(code, encoding="utf-8")
        cxx = parse_compiler(args.cxx) or [args.cxx]
        subprocess.run([*cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        subprocess.run([str(exe), "off"], check=True)


if __name__ == "__main__":
    main()
