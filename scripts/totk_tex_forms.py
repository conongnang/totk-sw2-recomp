"""The forms of native TEX (SM86 0xb60, 0xf60, 0x361) in the game's shader list, counted: which dimensions, LOD modes,
offsets and depth compares the lowering (gpu/vk/eden/shader_recompiler/frontend/ampere/lower_to_maxwell.h general_tex)
has to pack right, with three places of each (the stage's key and the instruction's byte offset in its code).

    python -I scripts/totk_tex_forms.py work/game/data/longshot_shaders.bin [--all]

Reads the build's shader list (builder/crates/build-assets/src/census.rs: "HKSEED01", u32 programs, u32 stages, then
each stage's u64 key, u32 stage, u32 control and code sizes, control, code); prints nothing of the game's code, only
counts and places. Without --all only the forms with a depth compare (bit 78). The fields: bits 61-63 the dimension
(1 2D, 2 3D, 3 CUBE, 5 ARRAY_2D, 7 CUBE_ARRAY), bit 60 the packing (1: the values split over Ra and Rb; every form of
five values in TotK has it clear), bits 87-89 the LOD mode (0 none, 1 LZ, 3 LL), bit 76 offsets, bit 77 PTP, bits
72-75 the mask. fix/shadowq (docs/totk/branch-shadowq.md).
"""
import argparse
import collections
import struct
import sys


def forms(data, every):
    if data[:8] != b"HKSEED01":
        sys.exit("not a shader list (HKSEED01)")
    _, stages = struct.unpack_from("<II", data, 8)
    p = 16
    count = collections.Counter()
    where = collections.defaultdict(list)
    for _ in range(stages):
        key, _stage, control, code = struct.unpack_from("<QIII", data, p)
        p += 20 + control
        end = p + code
        for o in range(p, end - 15, 16):
            w0, w1, w2 = struct.unpack_from("<III", data, o)
            op = w0 & 0xFFF
            if op not in (0xB60, 0xF60, 0x361):
                continue
            dc = (w2 >> 14) & 1
            if not dc and not every:
                continue
            form = (f"{op:#x}", f"dc{dc}", f"dim{(w1 >> 29) & 7}", f"packed{(w1 >> 28) & 1}", f"lod{(w2 >> 23) & 7}",
                    f"off{(w2 >> 12) & 1}", f"ptp{(w2 >> 13) & 1}", f"mask{(w2 >> 8) & 15}")
            count[form] += 1
            if len(where[form]) < 3:
                where[form].append(f"{key:016x}@{o - p:x}")
        p = end
    return count, where


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("shaders")
    parser.add_argument("--all", action="store_true", help="every TEX form, not only those with a depth compare")
    args = parser.parse_args()
    with open(args.shaders, "rb") as f:
        count, where = forms(f.read(), args.all)
    for form, n in count.most_common():
        print(n, " ".join(form), " ".join(where[form]))


if __name__ == "__main__":
    main()
