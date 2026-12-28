"""fix/taa: TotK's temporal anti-aliasing on Longshot's chain (gpu/vk/totk_taa.h; vk_temporal.cpp, vk_draw.cpp, vk_fsr3.cpp).

Compiles and runs tests/test_totk_taa.cpp (which block is TotK's scene camera, which engines run before its bloom, the
viewport jitter's arithmetic against the chain's unjitter), and checks that the renderer uses them as described: the gate by
the build id, the camera read from the vertex stage's binding 1, the place learned at the next frame's first scene camera,
the camera given the viewport's offset, the jitter applied in dynamic_state with no fast path for a jittered draw, the
skinned-draw actor motion left out for TotK, FSR 3.1 taking linear light before the bloom, and the switches' rows.
No game, GPU or vendor SDK required.

python -I -B tests/test_totk_taa.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]


def between(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def need(text, needles, where):
    for n in needles:
        if n not in text:
            raise SystemExit(f"{where} lacks {n}")


def check_sources():
    vk = ROOT / "gpu" / "vk"
    chain = (vk / "vk_temporal.cpp").read_text(encoding="utf-8")
    draw = (vk / "vk_draw.cpp").read_text(encoding="utf-8")
    fsr3 = (vk / "vk_fsr3.cpp").read_text(encoding="utf-8")
    switches = (vk / "switches.def").read_text(encoding="utf-8")

    gate = between(chain, "bool temporal_totk() {", "\n}\n")
    need(gate, ["host->game_build()", "totk_taa::is_totk(build)", 'getenv("RX_VK_TOTK_TAA")'], "temporal_totk")
    wanted = between(chain, "bool pre_bloom_wanted(int mode) {", "\n}\n")
    if wanted.index("if (temporal_totk()) return totk_taa::pre_bloom_mode(mode);") > wanted.index("opts.dlss_pre_bloom"):
        raise SystemExit("pre_bloom_wanted: TotK's engines are not decided before OoT's row")

    note = between(chain, "void temporal_note_scene_draw(const Texture* color0", "\nbool temporal_dlss_drawing() {")
    need(note, ["totk_taa::kCameraBytes", "totk_taa::camera_block(c, width, height)",
                "temporal_totk_viewport_jitter(depth, px)", "totk_taa::jitter_matrix(k.current, clip);",
                "totk_taa::jitter_matrix(k.projection, clip);", "k.jitter[0] = clip[0], k.jitter[1] = clip[1];",
                "s.out_w.store(width, std::memory_order_relaxed)"], "temporal_note_scene_draw")
    pre = between(chain, "bool temporal_pre_bloom(VkCommandBuffer cmd", "\n}\n")
    need(pre, ["totk_taa::bloom_start(s.pre.ran, scene->width, target_w, n)", "(s.pre.ran = true)"], "temporal_pre_bloom")
    need(pre, ["totk_taa::scale_draw(n, colors[0] != scene, scene->width, target_w)",
               "totk_taa::native_scene(scene->width, scene->height, s.totk_pic_w.load"], "temporal_pre_bloom")
    scale = between(chain, "static bool totk_scale_draw(VkCommandBuffer cmd", "\n}\n")
    need(scale, ["s.totk_pic_w.store(target_w",
               "draw_engine(cmd, s, mode, cam, key, true, in, in_view, out, out_view, 0)", "if (skip) *skip = true;"],
         "totk_scale_draw")
    need(draw, ["if (pre_skip) SKIP_HERE();"], "vk_draw.cpp")
    if pre.index("totk_taa::bloom_start") > pre.index("end_pass(cmd);"):
        raise SystemExit("temporal_pre_bloom: TotK's place is decided after the pass is ended")

    jit = between(chain, "bool temporal_totk_viewport_jitter(const Texture* depth, float px[2]) {", "\n}\n")
    need(jit, ["totk_jitter_mode() != 2", "s.totk_depth[0]", "totk_jitter_now(s, now)", "totk_taa::jitter_pixels(now, totk_phases(s), px);"],
         "temporal_totk_viewport_jitter")
    now_ = between(chain, "bool totk_jitter_now(State& s, uint64_t now) {", "\n}\n")
    need(now_, ["s.totk_pre_frame.load", "totk_taa::pre_bloom_mode(temporal_mode())"], "totk_jitter_now")
    cam = between(chain, "bool temporal_totk_camera_jitter(uint64_t addr, float clip[2]) {", "\n}\n")
    need(cam, ["totk_jitter_mode() != 1", "s.totk_cam_frame[i].load(std::memory_order_relaxed) >= now", "totk_jitter_now(s, now)",
               "totk_taa::clip_from_pixels("], "temporal_totk_camera_jitter")
    need(note, ["else temporal_totk_camera_jitter(camera, clip);", "s.totk_cam_frame[s.totk_cam_at].store(now"],
         "temporal_note_scene_draw")
    if note.index("temporal_totk_camera_jitter(camera, clip)") > note.index("s.totk_cam_frame[s.totk_cam_at].store(now"):
        raise SystemExit("temporal_note_scene_draw: a block taken this frame would read as jittered in it")
    ub = between(draw, "VkDescriptorBufferInfo uniform_range(const NvnState& s, const Stage& st, uint32_t index) {", "\n}\n")
    need(ub, ["if (index == 3 + totk_taa::kCameraBinding) [[unlikely]] {", "temporal_totk_camera_jitter(u.addr, jitter_clip)",
              "if (n >= 0x70) totk_taa::jitter_matrix(m + 0x30 / 4, jitter_clip);",
              "if (n >= 0xb0) totk_taa::jitter_matrix(m + 0x70 / 4, jitter_clip);"], "uniform_range")
    # (one jittered copy a recording for each block, contents and jitter: a copy for each draw filled the streams and
    # split every frame into a dozen recordings, 22 fps at FSR 3.1. The copy is found before a new one is made)
    # (issue 29: and it is found without reading the block, which every draw did, hashing it too)
    stands = "if (k.stands(u.addr, n, jitter_clip, updates, view)) return stood++, VkDescriptorBufferInfo{k.buf, k.at, n};"
    stamps = "const uint64_t updates = ub_generation(), view = memory_capture_view();"
    need(ub, [stamps, stands, "if (!ub_read(u.addr, raw.data(), k.n) || !k.same(raw.data())) continue;",
              "k.updates = updates, k.view = view;", "if (!ub_read(u.addr, raw.data(), n))"], "uniform_range")
    if not ub.index(stamps) < ub.index(stands) < ub.index("ub_read(u.addr, raw.data()"):
        raise SystemExit("uniform_range: TotK's camera block is read before the recording's copy is asked whether it stands")
    if ub.index("ub_read(u.addr, raw.data(), k.n)") > ub.index("stream_alloc(n, align);\n                    if (at == UINT64_MAX) return bi;\n                    std::memcpy(cur->mapped + at, raw.data(), n);"):
        raise SystemExit("uniform_range: TotK's camera copy is made before the recording's earlier copy is looked for")
    need(draw, ["r.totk_cam[0].on = r.totk_cam[1].on = false, r.totk_cam_next = 0;"], "vk_draw.cpp")
    engine = between(chain, "bool draw_engine(VkCommandBuffer cmd", "\n}  // namespace")
    need(engine, ["s.totk_pre_frame.store(now, std::memory_order_relaxed);"], "draw_engine")
    skins = between(chain, "void temporal_note_skinned_draw(const SkinnedDraw& k) {", "State& s = st();")
    need(skins, ["if (temporal_totk()) return;"], "temporal_note_skinned_draw")

    need(draw, ['#include "totk_taa.h"', "static const int kCamBinding = temporal_totk() ? totk_taa::kCameraBinding : 0;",
                "temporal_note_scene_draw(cam_color, at.width, at.height, at.depth, cam_ubo.addr, cam_ubo.size);",
                "kCamBinding && at.n > 1 ? temporal_totk_scene_among(at.color, at.n) : at.color[0];",
                "totk_taa::whole_viewport(s.viewport[0], at.width, at.height)"],
         "vk_draw.cpp")
    if "temporal_note_scene_draw(at.color[0]" in draw or "temporal_note_scene_draw(cam_color, at.width, at.height, at.depth, s.ubo[0][0]" in draw:
        raise SystemExit("vk_draw.cpp: a scene camera still read from binding 0 whatever the game")
    dyn = between(draw, "void dynamic_state(VkCommandBuffer cmd", "\n}\n")
    need(dyn, ["const bool jittered = at.depth && temporal_totk_viewport_jitter(at.depth, jitter_px);",
               "if (!jitter_seen && !dump_on()",
               "if (jittered) [[unlikely]] totk_taa::jitter_viewport(d.vp.x, d.vp.y, jitter_px);"], "dynamic_state")
    if dyn.index("totk_taa::jitter_viewport") < dyn.index("d.vp = {vx, vy + vh"):
        raise SystemExit("dynamic_state: the jitter is applied before the viewport is made")

    # (fix/taa2: the effects point, before the particles: the draw's depth told against the scene camera's, the engine run
    # before the draw into the scene at the point, and the bloom's start kept for the frames the point does not hold)
    need(pre, ["totk_taa::effects_draw(s.totk_fx, totk_point(), now, n, kind) && !s.pre.ran",
               "depth == s.cam.depth ? totk_taa::Depth::Scene",
               "if (!effects) return s.pre.scene_draw(), copied;", "if (totk && effects) s.totk_fx_ran++;"],
         "temporal_pre_bloom")
    need(chain, ['totk_taa::point_from(getenv("RX_VK_TOTK_TAA_POINT"))'], "vk_temporal.cpp")
    if pre.index("totk_taa::effects_draw(") > pre.index("end_pass(cmd);"):
        raise SystemExit("temporal_pre_bloom: TotK's effects point is decided after the pass is ended")
    need(draw, ["at.height, &pre_skip, at.depth, pre_state);"], "vk_draw.cpp")
    need(fsr3, ["bool chain_hdr() { return scene_rgba16f() || temporal_hdr_input(); }"], "vk_fsr3.cpp")
    need(pre, ['env_switch("RX_VK_TOTK_UPSCALE") == 1'], "temporal_pre_bloom")
    for name in ("RX_VK_TOTK_TAA", "RX_VK_TOTK_JITTER", "RX_VK_TOTK_UPSCALE", "RX_VK_TOTK_TAA_POINT", "RX_VK_TOTK_TAA_TRACE"):
        if f"SW({name}," not in switches:
            raise SystemExit(f"switches.def lacks {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    args = parser.parse_args()
    check_sources()
    with tempfile.TemporaryDirectory(prefix="totk-taa-") as tmp:
        exe = Path(tmp) / "totk-taa.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/test_totk_taa.cpp"),
                        "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
