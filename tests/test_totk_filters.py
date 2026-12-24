"""Issue 19: the post-processing filters in TotK (gpu/vk/totk_picture.h, reshade/fx_watch.h; vk_draw.cpp, fx_runtime.cpp).

A ReShade preset was drawn only on the output of Ocarina of Time's upscale network, a dispatch TotK has not, so every preset
picked in TotK did nothing and the log said nothing. The real guard of vk_draw.cpp's draw() is compiled here over stand-ins:
the preset is recorded once after TotK's FXAA draw (or the engine's upscale in its place), outside the pass, and not after
another program's draw, a draw left out, a draw into another target, with no preset, nor in another game. In a frame the game
leaves FXAA out of (a field of view of 120) it is recorded once too, on the bloom composite's target, before the first draw
into it or from it: the HUD's, or the window's copy. The real present()
is too: a picked preset that is not drawn is said once in the log, with the reason, and once more when it is drawn again.
Frame generation's copy of the picture without the HUD (framegen_hud_before) goes to the same places, after the preset: it was
made at that network's dispatch alone, so TotK's HUD was interpolated with the scene.
And the presets of game/mods/reshade-presets all draw on an SDR picture (HDR Vibrance did nothing without Native HDR), and
the Graphics rows that do nothing in TotK are hidden there. No game, GPU or driver.

    python -I -B tests/test_totk_filters.py [--cxx CXX]
"""
import argparse
import os
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import between, block  # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"

FIXTURE = r"""
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "totk_picture.h"
#include "reshade/fx_watch.h"
#define CHECK(x) do { if (!(x)) { std::printf("failed, line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using VkCommandBuffer = int*;
#define VK_NULL_HANDLE nullptr
struct Texture { int id; };
struct Host { const char* (*game_build)(); };
const char* build = "";
Host host_of{[] { return build; }};
Host* host = &host_of;
struct { bool hdr = false; } dev;
struct { int hdr = 0; } opts;
std::string events;
void end_pass(VkCommandBuffer) { events += "end "; }
void draw_state_disturbed() { events += "disturbed "; }
std::vector<std::string> said;
void logf(const char* f, ...) {
    char b[400];
    va_list a;
    va_start(a, f);
    std::vsnprintf(b, sizeof b, f, a);
    va_end(a);
    said.push_back(b);
}
bool hud_wanted = false;   // (frame generation asks for TotK's picture without the HUD: vk_framegen.cpp)
Texture* hud_of = nullptr;
bool framegen_totk_hud_wanted() { return hud_wanted; }
void framegen_hud_before(VkCommandBuffer, Texture* t, uint32_t level) {
    CHECK(level == 0);
    hud_of = t, events += "hudless ";
}
namespace mkwvk::reshade {
std::atomic<bool> enabled{true};
bool records = true, native = false;
Texture* on = nullptr;
bool record(VkCommandBuffer, Texture* t, uint32_t level, bool hdr) {
    CHECK(level == 0);
    on = t, native = hdr, events += "record ";
    return records;
}
struct State {
    std::mutex mutex;
    struct { int preset = 2; } request;
    Watch watch;
    bool drawn = false;
    const char* undrawn = nullptr;
};
State& state() { static State s; return s; }
@PRESENT@
}
namespace reshade = mkwvk::reshade;
struct Program { uint64_t key; };
struct Targets { int n = 1; Texture* color[8]{}; uint32_t color_level[8]{}, color_layer[8]{}, width = 3840, height = 2160; };
enum { DRAWN, LEFT_OUT, ENGINE };
uint64_t frame = 1;
uint64_t texture_frame_no() { return frame; }
std::vector<const Texture*> sampled;
std::vector<const Texture*>& gfx_sampled() { return sampled; }
void draw(VkCommandBuffer cmd, const Program& p, const Targets& at, int how) {
@GUARD@
    if (how == LEFT_OUT) return;
    const bool pre_skip = how == ENGINE;
@ENGINE@
    if (pre_skip) return;
@BEFORE@
    events += "draw ";
    reshade_guard.drawn = true;
}

int main(int argc, char**) {
    int c = 0;
    Texture picture{1};
    Targets at;
    at.color[0] = &picture;
    const Program fxaa{0x3970ec707e5e4becull}, hud{0xe62ff877ad6bedf0ull};
    const auto drew = [&](const Program& p, const Targets& t, int how = DRAWN) { return events.clear(), draw(&c, p, t, how), events; };
    build = argc > 1 ? "e0f3ccfaf50065ae4ea01eb5aeb13b1a45da3348" : "6fc84352f8ff29908d3e708f11be183a9593c8e6000000000000000000000000";
    if (argc > 1) {   // (another game: its build is read once)
        CHECK(drew(fxaa, at) == "draw ");
        hud_wanted = true;
        CHECK(drew(fxaa, at) == "draw ");
        return 0;
    }
    CHECK(drew(fxaa, at) == "draw end record disturbed " && reshade::on == &picture && !reshade::native);
    CHECK(drew(fxaa, at, ENGINE) == "end record disturbed ");
    CHECK(drew(fxaa, at, LEFT_OUT) == "");
    CHECK(drew(hud, at) == "draw ");
    reshade::records = false;   // (still compiling: what the draw path bound stands)
    CHECK(drew(fxaa, at) == "draw end record ");
    reshade::records = true;
    Targets other = at;
    other.width = 320, other.height = 180;
    CHECK(drew(fxaa, other) == "draw ");
    other = at, other.n = 2;
    CHECK(drew(fxaa, other) == "draw ");
    other = at, other.color_level[0] = 1;
    CHECK(drew(fxaa, other) == "draw ");
    dev.hdr = true, opts.hdr = 2;
    CHECK(drew(fxaa, at) == "draw end record disturbed " && reshade::native);
    reshade::enabled = false;
    CHECK(drew(fxaa, at) == "draw ");
    reshade::enabled = true, dev.hdr = false;

    // (a frame: the composite into the picture, then what follows; the copy FXAA reads goes into another target)
    const Program composite{0xb54d1315c967e5caull}, copy{0xab5a27abbe1ac6a4ull}, window{0x92571a803c3187f8ull};
    const Program widget{0x0c48ea298f2b9450ull};
    Texture copied{2}, shown{3}, small{4};
    Targets to_copy = at, to_window = at, to_widget = at;
    to_copy.color[0] = &copied, to_window.color[0] = &shown;
    to_widget.color[0] = &small, to_widget.width = to_widget.height = 144;
    const auto reads = [&](const Program& p, const Targets& t, const Texture* from) {
        sampled = {from};
        const std::string e = drew(p, t);
        sampled.clear();
        return e;
    };
    const std::string before = "end record disturbed draw ";
    frame++;   // (with FXAA: after it alone, as before)
    CHECK(drew(composite, at) == "draw " && reads(copy, to_copy, &picture) == "draw ");
    CHECK(reads(fxaa, at, &copied) == "draw end record disturbed ");
    CHECK(drew(hud, at) == "draw " && reads(window, to_window, &picture) == "draw ");
    frame++;   // (without it: before the HUD's first draw, once)
    reshade::on = nullptr;
    CHECK(drew(composite, at) == "draw " && drew(widget, to_widget) == "draw ");
    CHECK(drew(hud, at) == before && reshade::on == &picture);
    CHECK(drew(hud, at) == "draw " && reads(window, to_window, &picture) == "draw ");
    frame++;   // (and no HUD: before the window's copy)
    CHECK(drew(composite, at) == "draw " && reads(window, to_window, &picture) == before);
    frame++;   // (FXAA left out, its pipeline not made: before the HUD)
    CHECK(drew(composite, at) == "draw " && reads(copy, to_copy, &picture) == "draw ");
    CHECK(drew(fxaa, at, LEFT_OUT) == "" && drew(hud, at) == before);
    frame++;   // (another pass between the composite and FXAA: before it, and not again after FXAA)
    CHECK(drew(composite, at) == "draw " && reads(widget, to_widget, &picture) == before);
    CHECK(drew(fxaa, at) == "draw " && drew(hud, at) == "draw ");
    frame++;   // (the composite left out, or its frame gone: nothing waits)
    CHECK(drew(composite, at, LEFT_OUT) == "" && drew(hud, at) == "draw ");
    CHECK(drew(composite, at) == "draw ");
    frame++;
    CHECK(drew(hud, at) == "draw ");
    CHECK(drew(composite, at) == "draw ");
    reshade::enabled = false;
    CHECK(drew(hud, at) == "draw ");

    // (frame generation's copy of the picture without the HUD: at the same places, once a frame, with no preset on and,
    // with one, after it, so the preset is not taken for the HUD)
    hud_wanted = true;
    for (const bool preset : {false, true}) {
        reshade::enabled = preset;
        const std::string done = preset ? "end record disturbed hudless " : "end hudless ";
        frame++;
        hud_of = nullptr;
        CHECK(drew(composite, at) == "draw " && reads(copy, to_copy, &picture) == "draw ");
        CHECK(reads(fxaa, at, &copied) == "draw " + done && hud_of == &picture);
        CHECK(drew(hud, at) == "draw " && reads(window, to_window, &picture) == "draw ");
        frame++;
        CHECK(drew(composite, at) == "draw " && drew(hud, at) == done + "draw " && drew(hud, at) == "draw ");
        frame++;
        CHECK(drew(fxaa, at, ENGINE) == done && drew(fxaa, at, LEFT_OUT) == "");
    }
    hud_wanted = false, reshade::enabled = false;
    frame++;
    CHECK(drew(composite, at) == "draw " && drew(fxaa, at) == "draw " && drew(hud, at) == "draw ");
    reshade::enabled = true;

    auto& s = reshade::state();
    const auto presents = [&](uint32_t n, bool drawn) { for (uint32_t i = 0; i < n; i++) s.drawn = drawn, reshade::present(); };
    presents(2000, true);
    CHECK(said.empty());
    presents(reshade::kUndrawnPresents - 1, false);
    CHECK(said.empty());
    presents(1, true);   // (a load shorter than that says nothing)
    presents(reshade::kUndrawnPresents, false);
    CHECK(said.size() == 1 && said[0].find("not drawn in the last 600 presents: the game drew no 3D picture") != said[0].npos);
    presents(5000, false);
    CHECK(said.size() == 1);
    presents(10, true);
    CHECK(said.size() == 2 && said[1].find("drawn again") != said[1].npos);
    s.undrawn = "its reason";
    presents(5000, false);
    CHECK(said.size() == 3 && said[2].ends_with("presents: its reason"));
    s.watch = {}, s.request.preset = 0;   // (Off)
    presents(5000, false);
    CHECK(said.size() == 3);
    return 0;
}
"""


def need(text, needles, where):
    for n in needles:
        if n not in text:
            raise SystemExit(f"{where} lacks {n}")


def check_guard(cxx):
    draw = (VK / "vk_draw.cpp").read_text(encoding="utf-8")
    runtime = (VK / "reshade" / "fx_runtime.cpp").read_text(encoding="utf-8")
    guard = between(draw, "    static totk_picture::Waiting reshade_waiting;",
                    "    // (longshot) a mod's history blend after this program's draws")
    if not draw.index("struct ReshadeGuard {") < draw.index("struct HistoryGuard {") < draw.index("struct AfterGuard {"):
        raise SystemExit("draw(): the preset must end after the mods' effects and the history blend, so be declared before them")
    engine = between(draw, "    if (pre_skip) reshade_guard.drawn = true;", "    if (pre_skip) SKIP_HERE();")
    before = between(draw, "    if (reshade_waiting.picture",
                     "    static const bool barrier_every = ")
    if not draw.index("gfx_sampled() = draw_sampled();") < draw.index("if (reshade_waiting.picture"):
        raise SystemExit("draw(): the waiting picture is looked for before the draw's textures are known")
    source = (FIXTURE.replace("@BEFORE@", before).replace("@PRESENT@", block(runtime, "void present() {")).replace("@GUARD@", guard)
              .replace("@ENGINE@", engine))
    with tempfile.TemporaryDirectory(prefix="totk-filters-") as temp:
        src = Path(temp) / "filters.cpp"
        src.write_text(source, encoding="utf-8")
        exe = Path(temp) / ("filters.exe" if os.name == "nt" else "filters")
        subprocess.run([cxx, "-std=c++20", "-O0", "-Wall", "-I", str(VK), "-o", str(exe), str(src)], check=True)
        for args in ([], ["other-game"]):
            done = subprocess.run([str(exe), *args], capture_output=True, text=True)
            if done.returncode:
                raise SystemExit(f"the guard {args}: {done.stdout}{done.stderr}")
    # (the ways out of draw() that drew triangles: the quads' and the end; the others are the mesh draws')
    if draw.count("st_draws++, ps.draws++;\n        reshade_guard.drawn = true;\n        return;") != 1 or \
            draw.count("st_draws++, ps.draws++;\n    reshade_guard.drawn = true;\n}") != 1:
        raise SystemExit("draw(): a way out that drew does not tell the ReShade guard")
    need((VK / "vk_replay.cpp").read_text(encoding="utf-8"),
         ["if (reshade::enabled.load(std::memory_order_relaxed)) reshade::present();"], "vk_replay.cpp")
    record = block(runtime, "bool record(VkCommandBuffer cmd, Texture* picture, uint32_t level, bool native_hdr) {")
    if record.count('s.undrawn = "') != 2 or record.count("s.undrawn = s.work.valid()") != 1 or \
            "s.drawn = true, s.undrawn = nullptr;" not in record or record.index("s.drawn = true") < record.index("render(cmd, *s.active"):
        raise SystemExit("reshade::record: an early way out gives no reason, or the effect is told before it is recorded")
    print("ReShade on TotK's picture: recorded once a frame, with FXAA and without, outside the pass; its silences are said; the HUD-less copy after it")


def check_rows():
    presets = sorted((ROOT / "game/mods/reshade-presets/reshade/presets").glob("*.ini"))
    stuck = [p.stem for p in presets if "LongshotColorSpace=Any" not in p.read_text(encoding="utf-8")]
    if len(presets) != 25 or stuck:
        raise SystemExit(f"{len(presets)} presets; these draw in one colour space alone: {stuck}")
    rows = {s["id"]: s for s in tomllib.loads((ROOT / "game/mods/graphics/mod.toml").read_text(encoding="utf-8"))["settings"]}
    for dead in ("sharpness", "dlss_pre_bloom", "game_aa"):
        if rows[dead].get("hideWhen") != "game.totk":
            raise SystemExit(f"{dead} does nothing in TotK and is not hidden there")
    for works in ("reshade_preset", "reshade_user_pick", "reshade_rescan", "anisotropic_filtering", "upscaling"):
        if "hideWhen" in rows[works]:
            raise SystemExit(f"{works} works in TotK and is hidden")
    print("The 25 presets draw in SDR and in HDR; the Graphics rows dead in TotK are hidden there")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="clang++")
    check_guard(parser.parse_args().cxx)
    check_rows()
