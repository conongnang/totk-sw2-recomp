"""TotK's shadows on far cliffs flickered while Link walked: they are looked up at a half-size distance made of the scene's depth, whose
steps are metres there. It is made of the distance the scene's passes wrote beside it now
(gpu/vk/eden/shader_recompiler/ir_opt/scene_distance_pass.h; no game/GPU).

Runs the pass on synthetic IR (tests/scene_distance_ir.cpp), and checks in the sources that graphics translation runs it, that its program
is kept apart in the program cache, and that the renderer binds the texture, which the draw-ahead helper leaves to the render thread.
python -I -B tests/test_scene_distance.py [--cxx clang++]
"""
# SPDX-License-Identifier: GPL-3.0-or-later
import argparse
import concurrent.futures
import os
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def build_and_run(cxx):
    flags = ["-std=c++20", "-include", str(VK / "compat" / "longshot_env.h"), "-O1", "-D_CRT_SECURE_NO_WARNINGS", "-DMKWVK_INCLUDES=2"]
    for header in ("algorithm", "bit", "cstdio", "cstdlib", "cstring", "functional", "string", "vector"):
        flags += ["-include", header]
    flags += ["-I" + str(p) for p in (VK / "compat", ROOT / "gpu" / "compat", VK / "eden", ROOT / "gpu" / "third_party" / "suyu")]
    sources = [ROOT / "tests" / "scene_distance_ir.cpp", *sorted((VK / "eden" / "shader_recompiler" / "frontend" / "ir").glob("*.cpp"))]
    with tempfile.TemporaryDirectory(prefix="scene-distance-") as temp:
        objs = [Path(temp) / f"{i:03d}.o" for i in range(len(sources))]
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count() or 2) as pool:
            list(pool.map(lambda job: subprocess.run([cxx, *flags, "-c", str(job[0]), "-o", str(job[1])], check=True), zip(sources, objs)))
        exe = Path(temp) / "fixture.exe"
        subprocess.run([cxx, *map(str, objs), "-o", str(exe)], check=True)
        run = subprocess.run([str(exe)], capture_output=True, text=True)
        print(run.stdout + run.stderr, end="")
        if run.returncode or "PASS" not in run.stdout:
            raise SystemExit("FAIL: the scene distance pass on synthetic IR")


def need(name, start, end, *parts):
    text = (VK / name).read_text(encoding="utf-8")
    at = text.find(start)
    if at < 0:
        raise SystemExit(f"FAIL: {name}: no {start!r}")
    part = text[at:text.index(end, at)]
    for p in parts:
        found = part.find(p)
        if found < 0:
            raise SystemExit(f"FAIL: {name}, {start!r}: no {p!r} in its place")
        part = part[found + len(p):]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="clang++")
    a = ap.parse_args()
    need("vk_shader.cpp", "std::unique_ptr<Translation> translate(", "\n}\n", "Stage::Fragment && scene_distance_on()", "SceneDistancePass(t->program)")
    need("vk_shader.cpp", "uint64_t translator_stamp()", "\n}\n", "if (scene_distance_on()) {", "add(&distance")
    need("vk_draw.cpp", "Targets targets(NvnState& s) {", "\n}\n", "scene_distance_note(at, s);", "cached_targets = at;")
    need("vk_draw.cpp", "for (const auto& d : info.texture_descriptors) {\n            FINE_SCOPE(FT_TEX);", "static thread_local std::vector<uint32_t> table;",
         "if (d.scene_distance) {", "scene_distance_view(tex, vt, &distance)", "if (own) view = own, tex = distance;", "draw_sampled().push_back(tex)", "continue;")
    need("ahead_draw.h", "for (const auto& d : info.texture_descriptors) {", "r->ops.push_back", "if (d.scene_distance) odd(")
    build_and_run(a.cxx)
    print("PASS")


if __name__ == "__main__":
    main()
