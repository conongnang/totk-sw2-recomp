"""A draw does not rebuild dynamic state that matches the draw before it.

python -I -B tests/test_same_dyn.py [--cxx g++] [--headers <Vulkan headers>]
"""
import argparse
import re
import subprocess
import tempfile
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))   # (tests/srccut.py: python -I leaves this folder off the path)
from srccut import block   # noqa: E402

RUN_ALL_ARGS = ["--headers", "{vulkan_headers}"]   # (draw_key.h includes Vulkan's, for its types)

ROOT = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default="g++")
    p.add_argument("--headers", type=Path, help="the Vulkan headers, where the compiler does not find them itself")
    a = p.parse_args()
    source = (ROOT / "gpu" / "vk" / "vk_draw.cpp").read_text(encoding="utf-8")
    # (the functions run below are draw_key.h's, which vk_draw.cpp includes: they were cut out of vk_draw.cpp by their text)
    key = (ROOT / "gpu" / "vk" / "draw_key.h").read_text(encoding="utf-8")
    if '#include "draw_key.h"' not in source:
        raise SystemExit("vk_draw.cpp does not include draw_key.h: what runs below is not what a draw runs")
    for fn in ("bool dyn_same(",):
        if fn in source or fn not in key:
            raise SystemExit("draw_key.h is not the one place that defines " + fn)
    pack = block(source, "inline int dyn_inputs(")   # (the one list of inputs: dyn_pack copies them, the check in place compares them)
    if "return dyn_inputs(s, at, topo, mesh, wm_sig, o);" not in block(source, "int dyn_pack("):
        raise SystemExit("the inputs copied out are not the ones compared in place")
    for needle in ("s.viewport", "s.scissor", "s.chmask", "s.blend", "s.ds", "wm_sig", "s.poly"):
        if needle not in pack:
            raise SystemExit(f"dynamic state is remembered without {needle}")
    reads = lambda text: set(re.findall(r"info\.(\w+)", text))
    mask, sig = block(source, "uint32_t target_write_mask("), block(source, "uint64_t program_wm_sig(")
    if reads(mask) != reads(sig):
        raise SystemExit(f"target_write_mask reads {sorted(reads(mask))} but the program's write mask word is made from {sorted(reads(sig))}")
    body = block(source, "void dynamic_state(")
    # (the program in the key is what its write masks are made from: a draw of another program with the same masks is the same
    # state. The word is dyn_pack's argument, which dynamic_state gives it from the draw's program)
    if ("o.bytes(atb, &wm_sig, 8);" not in pack or
            "const uint64_t wm_sig = program_wm_sig(p);" not in body or
            "dyn_inputs(s, at, topo, mesh, wm_sig, o) == cb.dyn_fast.nb && !o.diff" not in body or
            "dyn_pack(s, at, topo, mesh, wm_sig, df, du, db)" not in body):
        raise SystemExit("dynamic state is remembered by program, not by what the program makes of the write masks")
    if body.index("dyn_same(") > body.index("std::memset(&d, 0"):
        raise SystemExit("dynamic state is built before checking the draw before it")
    guard = re.search(r"const bool may_keep = ([^;]*);", body)
    if not guard or any(x not in guard[1] for x in ("cb.dyn_valid", "cb.dyn_fast.on", "!jitter_seen", "hooks_gen == hooks_gen")):
        raise SystemExit("a clear's dynamic state is left unset")
    if body.count("if (may_keep") != 2 or body.count("return keeps();") != 2:
        raise SystemExit("dynamic state is kept somewhere that does not ask whether it may be")
    fixture = f'''#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define CHECK(x) do {{ if (!(x)) {{ std::fprintf(stderr, "FAIL:%d %s\\n", __LINE__, #x); std::exit(1); }} }} while (0)
#include "draw_key.h"
using namespace mkwvk;
int main() {{
    float fp[2]{{1.f, 2.f}}, cfp[2]{{1.f, 2.f}};
    uint32_t up[2]{{3, 4}}, cup[2]{{3, 4}};
    uint8_t raw[2]{{5, 6}}, craw[2]{{5, 6}};
    CHECK(dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    cfp[1] = 9.f;
    CHECK(!dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    cfp[1] = 2.f;
    cup[0] = 8;
    CHECK(!dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    cup[0] = 3;
    cup[1] = 4 | 1u << 31;   // (the last word, in its last byte: the words are compared whole)
    CHECK(!dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    cup[1] = 4;
    craw[1] = 7;
    CHECK(!dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    craw[1] = 6;
    cfp[0] = -0.f, fp[0] = 0.f;   // (the floats by value, as before: -0 is 0)
    CHECK(dyn_same(fp, 2, up, 2, raw, 2, cfp, cup, craw));
    CHECK(!dyn_same(fp, 0, up, 2, raw, 2, cfp, cup, craw));
    // (DynPack writes the inputs, DynDiff compares them in place: the same answer, but for -0 and 0, which the copy settles)
    struct Rec {{ float f[2]; uint32_t u[2]; uint8_t raw[19]; }} was{{}};
    uint8_t in[19];
    for (int i = 0; i < 19; i++) in[i] = (uint8_t)(i * 7 + 1);
    const auto give = [&](auto& o, float f1, uint32_t u1) {{ o.f(0, 1.5f), o.f(1, f1), o.u(0, 3), o.u(1, u1), o.bytes(0, in, 19); }};
    DynPack pk{{was.f, was.u, was.raw}};
    give(pk, 0.f, 4);
    CHECK(was.f[0] == 1.5f && was.u[1] == 4 && !std::memcmp(was.raw, in, 19));
    const auto differs = [&](float f1, uint32_t u1) {{ DynDiff o{{was.f, was.u, was.raw}}; give(o, f1, u1); return o.diff != 0; }};
    CHECK(!differs(0.f, 4));
    CHECK(differs(1.f, 4) && differs(0.f, 4 | 1u << 31) && differs(-0.f, 4));
    for (int i = 0; i < 19; i++) {{   // (every byte counts: the whole words and the tail)
        in[i] ^= 0x80;
        CHECK(differs(0.f, 4));
        in[i] ^= 0x80;
    }}
    CHECK(!differs(0.f, 4));
    std::printf("PASS: the same dynamic state is not built again\\n");
}}
'''
    with tempfile.TemporaryDirectory(prefix="same-dyn-") as tmp:
        cpp = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture"
        cpp.write_text(fixture, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "gpu" / "vk"),
                        *(["-I", str(a.headers)] if a.headers else []), str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
