"""Issue 21: draws that sample a target they write, whose compressed blocks an RX 7900 XTX read as noise (gpu/vk/self_read.h,
vk_texture.cpp, vk_draw.cpp; no game/GPU).

Compiles and runs tests/test_self_read.cpp: the rules of which images are made uncompressed and how, and, cut out of
vk_draw.cpp, the two functions that record such a draw depth first. Checks in the sources that the images are made by those
rules wherever vk_texture.cpp makes one of a texture's again, that the device asks for what they need, and that the draw code
calls the two functions around its draws. Which drivers get it: tests/test_device_policy.py. A draw that samples and writes what
its pass wrote before it: tests/test_vk_cmd_fast.py.

--gpu builds and runs gpu/vk/tests/self_read_probe.cpp too, on this PC's GPU (Windows; a few seconds; no game, no window): it counts
the wrong pixels with and without the fix. Not part of a run of all the checks.
python -I -B tests/test_self_read.py [--cxx clang++] [--headers <Vulkan headers>] [--gpu] [--keep <folder>]
"""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # (python -I leaves the check's own folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

ROOT = Path(__file__).resolve().parents[1]
VK = ROOT / "gpu" / "vk"


def need(text, where, parts):
    at = 0
    for part in parts:
        found = text.find(part, at)
        if found < 0:
            raise SystemExit(f"FAIL: {where}: no {part!r}" + (" after the ones before it" if part in text else ""))
        at = found + len(part)


def check_sources(draw):
    texture = (VK / "vk_texture.cpp").read_text(encoding="utf-8")
    # a new image: which it is, its usage before the create info takes it, the chain before anything makes an image of it
    need(texture, "vk_texture.cpp create()",
         ["x.self_read = !x.sparse && self_read::wanted(as_target, !depth,", "if (x.self_read) x.usage |= self_read::usage(dev.self_read);",
          "ci.usage = x.usage;", "if (x.self_read) self_read::chain(dev.self_read, ci, self_read_chain);",
          "if (output_probe) {", "output_probe->shape.pNext = nullptr;", "pool_key_of(ci)"])
    # (VRAM compaction makes it again to move it)
    need(texture, "vk_texture.cpp, the compaction's copy",
         ["ci.usage = t->usage;", "if (t->self_read) self_read::chain(dev.self_read, ci, self_read_chain);",
          "ok = vkCreateImage(dev.device, &ci, nullptr, &image) == VK_SUCCESS;"])
    need((VK / "vk_main.cpp").read_text(encoding="utf-8"), "vk_main.cpp create_device()",
         ["device_policy_env(dev.policy,", "if (dev.policy.self_read_targets) {",
          "dev.self_read.usage = ask(VK_EXT_ATTACHMENT_FEEDBACK_LOOP_LAYOUT_EXTENSION_NAME",
          "dev.self_read.control = ask(VK_EXT_IMAGE_COMPRESSION_CONTROL_EXTENSION_NAME", "vkCreateDevice(dev.physical"])
    call = "vkCmdDrawIndexed(cmd, (uint32_t)d.count, (uint32_t)std::max(1, d.instances), first_index, d.base_vertex,"
    need(draw, "vk_draw.cpp draw()",
         ["const bool twice = draw_depth_first(p, s, at, d, samples, writes);", "occ.issue();", "depth_first_state(cmd, 0);", call,
          "depth_first_state(cmd, 1);", call, "if (twice) depth_first_state(cmd, 2);"])
    need(block(draw, "void draw_begin_recording("), "draw_begin_recording()", ["self_read_begin_recording();"])
    begin = block(draw, "void self_read_begin_recording()")
    need(begin, "self_read_begin_recording()", ["self_read::drops_draws(dev.driver_id, dev.props.deviceType, dev.props.driverVersion)",
                                                'env_on_or("RX_VK_SELF_READ_DEPTH_FIRST", dev.policy.equal_depth_bias > 0 || drops ? 0 : 1)'])
    need(begin, "self_read_begin_recording()", ['ab("RX_VK_SELF_READ_PASS", pass_env)', 'ab("RX_VK_SELF_READ_DEPTH_FIRST", first_env) && dev.eds3_blend'])
    switches = (VK / "switches.def").read_text(encoding="utf-8")
    for name in ("RX_VK_SELF_READ_TARGETS, kill", "RX_VK_SELF_READ_PASS, kill", "RX_VK_SELF_READ_DEPTH_FIRST, kill", "RX_VK_TARGET_COMPRESS, diag"):
        need(switches, "switches.def", [f"SW({name}, bool,"])


def run_probe(cxx, headers, tmp):
    glslang = ROOT / "toolchain/glslang/bin/glslang.exe"
    if not glslang.exists():
        raise SystemExit(f"--gpu needs {glslang} (scripts/dev.py tools)")
    for stage in ("vert", "frag"):
        subprocess.run([str(glslang), "-V", "--target-env", "vulkan1.3", "--vn", f"self_read_probe_{stage}",
                        "-o", str(tmp / f"self_read_probe_{stage}.h"), str(VK / "tests" / f"self_read_probe.{stage}")],
                       check=True, stdout=subprocess.DEVNULL)
    exe = tmp / "self_read_probe.exe"
    subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-static", "-isystem", headers, "-I", str(tmp),
                    str(VK / "tests/self_read_probe.cpp"), "-o", str(exe)], check=True)
    r = subprocess.run([str(exe)], timeout=110)
    if r.returncode not in (0, 77):
        raise SystemExit(f"FAIL: the probe ended with {r.returncode}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    default = "clang++"
    local = ROOT / "tools/llvm-mingw/bin/clang++.exe"
    if not shutil.which(default) and local.exists():
        default = str(local)
    parser.add_argument("--cxx", default=default)
    parser.add_argument("--headers", default=str(ROOT / "tools/headers/vulkanheaders/v1.4.345/include"))
    parser.add_argument("--gpu", action="store_true")
    parser.add_argument("--keep", type=Path, help="a folder for the built probe, instead of a temporary one")
    args = parser.parse_args()
    draw = (VK / "vk_draw.cpp").read_text(encoding="utf-8")
    check_sources(draw)
    fixture = (ROOT / "tests/test_self_read.cpp").read_text(encoding="utf-8")
    for mark, head in (("/* DEPTH_FIRST */", "static bool draw_depth_first("), ("/* DEPTH_FIRST_STATE */", "static void depth_first_state(")):
        fixture = fixture.replace(mark, block(draw, head))
    with tempfile.TemporaryDirectory(prefix="self-read-") as tmp:
        tmp = Path(tmp)
        (tmp / "fixture.cpp").write_text(fixture, encoding="utf-8")
        exe = tmp / "self-read.exe"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-Wno-missing-field-initializers", "-DVK_NO_PROTOTYPES", "-isystem", args.headers,
                        "-I", str(VK), str(tmp / "fixture.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)
        if args.gpu:
            if args.keep:
                args.keep.mkdir(parents=True, exist_ok=True)
            run_probe(args.cxx, args.headers, args.keep or tmp)


if __name__ == "__main__":
    main()
