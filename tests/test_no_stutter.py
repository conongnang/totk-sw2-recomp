"""fix/nostutter: stage libraries on by default for TotK NS2E, and what a draw whose pipeline is not ready does
(gpu/vk/no_stutter.h, vk_draw.cpp gpl_wanted and draw(), vk_xfer.cpp; no game/GPU).

Compiles and runs tests/test_no_stutter.cpp (the decisions), and checks that vk_draw.cpp takes them: gpl_wanted reads
RX_VK_GPL through no_stutter::totk_default with the game's build id and needs the ask without compiling for its default
(gpl_ask_only, defined before it),
draw() asks no_stutter::decide with a read-back target's flag, and a texture copied into a buffer is marked read back.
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
        exe = Path(tmp) / "no-stutter.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/test_no_stutter.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
