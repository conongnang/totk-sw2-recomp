"""fix/nostutter: stage libraries on by default for TotK NS2E, and what a draw whose pipeline is not ready does
(gpu/vk/no_stutter.h, vk_draw.cpp gpl_wanted and draw(), vk_xfer.cpp; no game/GPU).

Compiles and runs tests/test_no_stutter.cpp (the decisions), and checks that vk_draw.cpp takes them: gpl_wanted reads
RX_VK_GPL through no_stutter::totk_default with the game's build id and needs the ask without compiling for its default
(gpl_ask_only, defined before it),
draw() asks no_stutter::decide with a read-back target's flag, and a texture copied into a buffer is marked read back.
Then a failing item icon's target history, replayed through vk_draw.cpp's own targets_one_shot and targets_note_icon
(check_icon; TotK Recomp's tests/icon_capture_check.py, 5634209c).
python -I -B tests/test_no_stutter.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def between(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def check_source():
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    if '#include "no_stutter.h"' not in draw:
        raise SystemExit("vk_draw.cpp does not include no_stutter.h")
    wanted = between(draw, "bool gpl_wanted() {", "\n}\n")
    for needle in ('getenv("RX_VK_GPL")', "no_stutter::totk_default(env, build)", "host->game_build()",
                   "(env || gpl_ask_only())"):
        if needle not in wanted:
            raise SystemExit(f"gpl_wanted lacks {needle}")
    body = draw[draw.index("void draw(VkCommandBuffer"):]
    body = body[:body.index("    dlss_trace_draw(s, p, d, at);")]
    pipe = between(body, "    if (!pe->ready.load(std::memory_order_acquire)) {", "\n    if (use.on) use.pipeline_made(")
    for needle in ("no_stutter::decide(", "targets_read_back(at)", "writes_memory(p)", "actor_turf", "targets_persistent(at)",
                   "quick_pipeline(*pe, p, s, at, topo, !may_skip)", "wait_for(pe->ready)"):
        if needle not in pipe:
            raise SystemExit(f"draw()'s pipeline step lacks {needle}")
    build = between(draw, "VkPrimitiveTopology topo, int part, bool* cold) {", "\n}\n")
    for needle in ("const bool link_step = part == 0 || part == 3 || (cold && (part == 1 || part == 2));",
                   "const bool gated = driver_faults_on() && !link_step;",
                   "if (driver_faults_on() && link_step && fault_quarantine().contains(p.key)) return VK_NULL_HANDLE;"):
        if needle not in build:
            raise SystemExit(f"build_graphics: the draw's link steps wait at the serial gate again (lacks {needle})")
    if build.index("const bool link_step") > build.index("fault_quarantine().begin("):
        raise SystemExit("build_graphics: the link steps are told apart after the gate")
    if "jobs_push(std::move(build), gpl_wanted() && !e->pipeline.load(std::memory_order_acquire), &e->ready," not in draw:
        raise SystemExit("graphics_pipeline: an entry no link could serve is not built ahead of the linked ones")
    rb = between(draw, "bool targets_read_back(const Targets& at) {", "\n}\n")
    if "read_back" not in rb or "written_back_for" not in rb:
        raise SystemExit("targets_read_back does not look at the targets' read-back marks")
    xfer = (ROOT / "gpu/vk/vk_xfer.cpp").read_text(encoding="utf-8")
    t2b = between(xfer, "vkCmdCopyImageToBuffer(cmd, s.tex->image, layout, span.buffer, 1, &c);", "\n    }\n")
    if "s.tex->read_back = true;" not in t2b:
        raise SystemExit("a texture copied into a buffer is not marked read back")
    sw = (ROOT / "gpu/vk/switches.def").read_text(encoding="utf-8")
    for name in ("RX_VK_GPL", "RX_VK_PIPE_READ_BACK"):
        if f"SW({name}," not in sw:
            raise SystemExit(f"switches.def lacks {name}")


ICON = r"""
#include "%(header)s"
#include <cstdint>
#include <cstdio>
enum VkFormat { VK_FORMAT_D32_SFLOAT = 126 };
struct Texture {
    VkFormat format = VK_FORMAT_D32_SFLOAT;
    uint64_t first_render_frame = 0, last_render_frame = 0, prev_render_frame = 0, icon_frame = 0;
};
struct Targets { Texture* color[8]{}; Texture* depth = nullptr; int n = 0; uint32_t width = 0, height = 0; };
static uint64_t frame_no;
static uint64_t texture_frame_no() { return frame_no; }
%(actual)s
static void rendered(Texture* t) {   // (vk_texture.cpp texture_rendered's frames)
    if (!t->first_render_frame) t->first_render_frame = frame_no;
    if (t->last_render_frame != frame_no) t->prev_render_frame = t->last_render_frame, t->last_render_frame = frame_no;
}
static void pass(const Targets& at) {   // (what begin_pass notes of its targets)
    for (int i = 0; i < at.n; i++)
        if (at.color[i]) rendered(at.color[i]);
    if (at.depth) rendered(at.depth);
    targets_note_icon(at);
}
static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) std::printf("FAIL: %%s\n", what), failures++;
}
int main() {
    // The colour targets served an earlier item, the light buffer a while ago; the preview drew the depth target last frame
    Texture colors[5], depth, face_color, face_depth;
    Targets parts;
    parts.n = 7, parts.width = parts.height = 177, parts.depth = &depth;
    const int slots[5] = {0, 1, 3, 5, 6};
    for (int i = 0; i < 5; i++) parts.color[slots[i]] = &colors[i];
    frame_no = 1184;
    for (Texture& t : colors) rendered(&t);
    frame_no = 1198;
    rendered(&depth);
    frame_no = 1199;
    Targets light;   // (the full-screen pass after the parts, into the light buffer alone)
    light.n = 1, light.width = light.height = 177, light.depth = &depth, light.color[0] = &colors[3];
    check(!targets_one_shot(light), "before any parts such a pass looks like a cube map's face");
    check(targets_one_shot(parts), "the item's parts get their pipelines");
    pass(parts);
    check(targets_one_shot(light), "the pass that finishes the icon gets its pipeline");
    pass(light);
    check(targets_one_shot(light), "its own begin does not make it a pass of every frame");
    // A cube map's face, with a depth target of its own, may still be left out, in its second pass too
    Targets face;
    face.n = 1, face.width = face.height = 64, face.depth = &face_depth, face.color[0] = &face_color;
    frame_no = 1180, rendered(&face_color);
    frame_no = 1198, rendered(&face_depth);
    frame_no = 1199;
    check(!targets_one_shot(face), "a cube map's face may be left out");
    pass(face);
    check(!targets_one_shot(face), "and so may its next pass");
    frame_no = 1200;   // (drawn again in the next frame: a picture of every frame, as before)
    check(!targets_one_shot(light), "a pass drawn in the frame before may be left out");
    return failures ? 1 : 0;
}
"""


def check_icon(cxx, tmp):
    """the replayed capture; and without the mark the finishing pass must fail it"""
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    actual = between(draw, "bool targets_square_d32(const Targets& at) {", "\nVkImageLayout depth_attachment_layout(")
    begin = between(draw, "void begin_pass(VkCommandBuffer cmd, const Targets& at,", "\n}\n")
    if "targets_note_icon(at);" not in begin:
        raise SystemExit("begin_pass does not mark an icon's depth target")
    mark = "at.depth->icon_frame = texture_frame_no();"
    if actual.count(mark) != 1:
        raise SystemExit("targets_note_icon's mark is not where this check looks for it")
    for name, code, passes in (("icon", actual, True), ("icon-unmarked", actual.replace(mark, "{}"), False)):
        source, exe = Path(tmp) / f"{name}.cpp", Path(tmp) / f"{name}.exe"
        source.write_text(ICON % {"header": (ROOT / "gpu/vk/no_stutter.h").as_posix(), "actual": code}, encoding="utf-8")
        subprocess.run([cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)], check=True)
        done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        if passes and done.returncode:
            raise SystemExit("an item icon's target history:\n" + done.stdout)
        if not passes and "the pass that finishes the icon" not in done.stdout:
            raise SystemExit("the control without the mark passed")
    print("PASS: the pass that finishes an item's icon waits for its pipeline (control: without the mark it does not)")


LINK = r"""
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include "%(header)s"
using VkPipeline = int*;
#define VK_NULL_HANDLE nullptr
using VkPrimitiveTopology = int;
struct Program {}; struct NvnState { int v = 0; }; struct Targets { int n = 0; };
struct PipeEntry { std::atomic<bool> ready{false}; std::atomic<VkPipeline> pipeline{nullptr}; std::atomic<bool> linking{false}; };
struct PipeJob { PipeEntry* e = nullptr; const Program* p = nullptr; NvnState s; Targets at; VkPrimitiveTopology topo{}; uint64_t cold[2]{}; bool predicted = false; };
int linked_one, full_one, links, builds;
bool cold_library;
template <class... A> void logf(const char*, A...) {}
VkPipeline gpl_link(const Program&, const NvnState& s, const Targets&, VkPrimitiveTopology, uint64_t cold[2]) {
    links++;
    if (s.v != 5) return nullptr;   // (the state is the draw's, copied)
    if (cold_library) { cold[0] = 9; return nullptr; }
    return &linked_one;
}
void pipe_build(const std::shared_ptr<PipeJob>& j) { builds++; j->e->pipeline = &full_one; j->e->ready = true; }
double link_budget_ms() { return 3; }
std::atomic<int64_t> st_links_worker{0}, st_links_worker_us{0};
struct Queued { std::function<void()> fn; bool urgent; const std::atomic<bool>* flag; std::function<void()> failed; };
std::deque<Queued> queue;
void jobs_push(std::function<void()> fn, bool urgent = false, const std::atomic<bool>* flag = nullptr, std::function<void()> failed = {}) {
    queue.push_back({std::move(fn), urgent, flag, std::move(failed)});
}
%(actual)s
int failed;
#define CHECK(x) ((x) ? (void)0 : (void)(failed++, printf("line %%d: %%s\n", __LINE__, #x)))
int main() {
    Program p; Targets at;
    for (int cold = 0; cold < 2; cold++) {
        cold_library = cold;
        links = builds = 0;
        PipeEntry e;
        { NvnState s; s.v = 5; CHECK(link_on_worker(e, p, s, at, 0, false) == &e); s.v = 0; }
        CHECK(e.linking && !e.ready && !e.pipeline.load() && !links && !builds);   // (nothing on the render thread)
        CHECK(queue.size() == 1 && queue[0].urgent && queue[0].flag == &e.ready && queue[0].failed);
        Queued q = std::move(queue.front()); queue.pop_front(); q.fn();
        CHECK(links == 1 && e.ready);
        if (cold) { CHECK(e.pipeline.load() == &full_one && builds == 1 && queue.empty()); continue; }
        CHECK(e.pipeline.load() == &linked_one && !builds);   // (drawn with before the optimised build)
        CHECK(queue.size() == 1 && !queue[0].urgent && !queue[0].flag);
        q = std::move(queue.front()); queue.pop_front(); q.fn();
        CHECK(builds == 1 && e.pipeline.load() == &full_one);
        PipeEntry thrown; { NvnState s; link_on_worker(thrown, p, s, at, 0, false); }
        queue.front().failed(); queue.clear();
        CHECK(thrown.ready);   // (a draw that waits for it goes on)
    }
    return failed ? 1 : 0;
}
"""


def check_link_worker(cxx, tmp):
    """link_on_worker as it is in the source, and draw()'s answer to an entry it holds"""
    draw = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    actual = between(draw, "PipeEntry* link_on_worker(", "\n}\n") + "\n}\n"
    source, exe = Path(tmp) / "link.cpp", Path(tmp) / "link.exe"
    source.write_text(LINK % {"header": (ROOT / "gpu/vk/no_stutter.h").as_posix(), "actual": actual}, encoding="utf-8")
    subprocess.run([cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(exe)], check=True)
    done = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
    if done.returncode:
        raise SystemExit("a link given to a worker:\n" + done.stdout)
    entry = between(draw, "PipeEntry* graphics_pipeline(", "\n}\n")
    ask, link = entry.index("if (link_budget.spent(texture_frame_no(), link_budget_ms()))"), entry.index("= gpl_link(p, s, at, topo, cold);")
    if not ask < link < entry.index("link_budget.spend(texture_frame_no(), link_us / 1000.0);"):
        raise SystemExit("graphics_pipeline does not ask the frame's link budget before a link and count it after")
    body = draw[draw.index("void draw(VkCommandBuffer"):]
    held = between(body, "} else if (pe->linking.load(std::memory_order_acquire)) {", "} else if (!pe->pipeline.load(")
    if "if (may_skip &&" not in held or "left_out_draw(pe, p.key, at)" not in held or "if (!may_skip) wait_for(pe->ready);" not in held:
        raise SystemExit("draw(): an entry a worker links is not left out where a later frame repeats it, and waited for elsewhere")
    print("PASS: past the frame's budget a worker links, the entry is ready once linked, and its full build comes after")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="no-stutter-") as tmp:
        check_icon(args.cxx, tmp)
        check_link_worker(args.cxx, tmp)
        exe = Path(tmp) / "no-stutter.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/test_no_stutter.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
