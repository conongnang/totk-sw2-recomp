"""The draw-state rules of gpu/vk/state_rules.h (recomp-audit ranks 7, 13, 14): which samplers read a depth image as data with
one texel, and the width a line draw takes. Compile and run the rules, and check vk_draw.cpp asks them where it makes samplers. No game or GPU is needed.
"""
import argparse
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]


def check_source():
    src = (ROOT / "gpu/vk/vk_draw.cpp").read_text(encoding="utf-8")
    for needle in ('#include "state_rules.h"',
                   "state_rules::depth_data_nearest(depth_data, compare, p.reduction,",
                   "off || depth_data_ab_linear());",
                   'env_on("RX_VK_DEPTH_DATA_LINEAR")',
                   "const bool point = depth_data_nearest(depth_data, compare, p);",
                   "ci.magFilter = ci.minFilter = VK_FILTER_NEAREST, ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;",
                   "if (point) aniso = 1.0f;"):
        if needle not in src:
            raise SystemExit("vk_draw.cpp no longer has: " + needle)
    # (both bind sites pass whether the image is a depth image read without a compare)
    if src.count("tex && tex->levels <= 1,\n") < 2 or src.count("depth_img && !d.is_depth);") < 2:
        raise SystemExit("vk_draw.cpp's texture bindings no longer pass depth_img && !d.is_depth to sampler_for")
    # (rank 13: a line draw sets the game's width, and the reset of the dynamic state keeps the width it set known)
    for needle in ("line_width_draw(cmd, s, topo);",
                   "state_rules::draws_lines((int)topo, s.poly.mode)",
                   "dev.features.wideLines, dev.props.limits.lineWidthRange[0]",
                   "vkCmdSetLineWidth(cmd, 1.0f), cb.line_w = 1.0f,"):
        if needle not in src:
            raise SystemExit("vk_draw.cpp no longer has: " + needle)
    rep = (ROOT / "gpu/vk/vk_replay.cpp").read_text(encoding="utf-8")
    if "case NOP_RASTER_SIZE:" not in rep or "NOP_PUSH_CONST, NOP_RASTER_SIZE}" not in rep:
        raise SystemExit("vk_replay.cpp no longer keeps the width and size the game sets (NOP_RASTER_SIZE)")
    host = (ROOT / "host/nvn_native.c").read_text(encoding="utf-8")
    if "REC(CB(P(0)), NOP_RASTER_SIZE, nvn_p_raster_size)" not in host:
        raise SystemExit("host/nvn_native.c no longer records SetLineWidth / SetPointSize")
    # (the point form has its own key: never the game's linear sampler from the caches)
    if "compare ? 0xC0 : point ? 0xD7 : 0xAB" not in src:
        raise SystemExit("sampler_make's key no longer tells the point form apart")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="g++")
    args = parser.parse_args()
    check_source()
    with tempfile.TemporaryDirectory(prefix="state-rules-") as tmp:
        exe = Path(tmp) / "state-rules"
        subprocess.run([args.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror",
                        str(ROOT / "tests/state_rules_test.cpp"), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
