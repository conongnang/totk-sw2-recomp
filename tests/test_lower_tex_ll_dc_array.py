"""The Ampere -> Maxwell lowering reads TEX.LL.DC with five values the way the native packing has them (fix/shadows).

TotK's sun shadow compares are TEX.LL.DC.ARRAY_2D (native op 0xb60, bit 78 the depth compare, bits 87-89 the LOD mode 3):
five values, the layer, x and y in Ra..Ra+2, the LOD and the depth reference in Rb, Rb+1. The lowering packed every list of
five or more as four in Ra and the rest in Rb, so it took the register after y for the LOD and the LOD for the reference:
every LEQUAL compare passed and nothing in the world cast a shadow. Lists of four or fewer (2D.LL.DC: x, y | LOD,
reference) keep the packing they had.

fix/shadowq: the same holds for every list of five values with bit 60 clear, as all of TotK's are (scripts/totk_tex_forms.py
over its shader list): ARRAY_2D.LL and 3D.LL with offsets (243 uses) keep (layer or x, y, z) in Ra..Ra+2 and the LOD and
the offsets in Rb, Rb+1. In 198 of the 243 nothing writes Ra+3 in the 60 instructions before the TEX, while Rb+1 is
written in all of them, as with the shadow compares (Ra+3 unwritten before 5,972 of 6,315); the lowering read the LOD from
Ra+3 and the offsets from the LOD. A list of five values with bit 60 set (none in TotK) keeps four in Ra.
python -I -B tests/test_lower_tex_ll_dc_array.py [--cxx clang++]
"""
import argparse
import shutil
import subprocess
import tempfile
from pathlib import Path

RUN_ALL_ARGS = ["--cxx", "g++"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>
#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using Shader::Ampere::Instruction;
static Instruction insn(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { Instruction i{}; i.words[0] = a; i.words[1] = b; i.words[2] = c; i.words[3] = d; return i; }
static const Instruction exit_insn = insn(0x0000794d, 0, 0x03800000, 0x000fea00);   // EXIT
static Shader::Ampere::LoweredProgram lower(Instruction i) { return Shader::Ampere::LowerToMaxwell(std::vector<Instruction>{i, exit_insn}); }
// Maxwell MOV Rd, Rs (the lowering's copies into its scratch: coordinates to R250.., LOD, offsets and reference to R246..)
static uint64_t mov(uint32_t d, uint32_t s) { return 0x5c98000000000000ULL | (7ULL << 16) | d | (15ULL << 39) | (uint64_t{s} << 20); }
static bool has(const Shader::Ampere::LoweredProgram& r, uint64_t want) {
    return std::find(r.instructions.begin(), r.instructions.end(), want) != r.instructions.end();
}
// Native TEX (0xb60, PT): Rd 0, Ra, Rb, descriptor word 0x10 of buffer 2, dimension, mask 1 (R), offsets, depth compare, LOD mode
static Instruction tex(uint32_t a, uint32_t b, uint32_t dimension, bool offsets, bool dc, uint32_t lod) {
    const uint32_t w0 = 0xb60 | (7u << 12) | (0u << 16) | (a << 24);
    const uint32_t w1 = b | (0x10u << 8) | (2u << 22) | (dimension << 29);
    const uint32_t w2 = 0xffu | (1u << 8) | (uint32_t{offsets} << 12) | (uint32_t{dc} << 14) | (7u << 17) | (lod << 23);
    return insn(w0, w1, w2, 0x001fc200);
}
int main() {
    // TEX.LL.DC.ARRAY_2D, Ra = R4 (layer, x, y), Rb = R8 (LOD, reference): the game's shadow compare
    {
        const auto r = lower(tex(4, 8, 5, false, true, 3));
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 6)));   // layer, x, y
        CHECK(has(r, mov(246, 8)));    // the LOD from Rb
        CHECK(has(r, mov(247, 9)));    // the reference from Rb+1
        CHECK(!has(r, mov(246, 7)));   // not the register after y
    }
    // TEX.LL.DC 2D: four values, x, y | LOD, reference, as before
    {
        const auto r = lower(tex(4, 8, 1, false, true, 3));
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(246, 8)) && has(r, mov(247, 9)));
    }
    // TEX.LL.AOFFI.ARRAY_2D, bit 60 clear (fix/shadowq): (layer, x, y | LOD, offsets), as the compare's
    {
        const auto r = lower(tex(4, 8, 5, true, false, 3));
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 6)));
        CHECK(has(r, mov(246, 8)) && has(r, mov(247, 9)));   // the LOD from Rb, the offsets from Rb+1
        CHECK(!has(r, mov(246, 7)));                         // not the register after the layer, x and y
    }
    // TEX.LL.AOFFI.3D, bit 60 clear: (x, y, z | LOD, offsets)
    {
        const auto r = lower(tex(4, 8, 2, true, false, 3));
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 6)));
        CHECK(has(r, mov(246, 8)) && has(r, mov(247, 9)));
    }
    // Five values with bit 60 set (no such form in TotK): four in Ra and the rest in Rb, as before
    {
        Instruction i = tex(4, 8, 5, true, false, 3);
        i.words[1] |= 1u << 28;
        const auto r = lower(i);
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 6)));
        CHECK(has(r, mov(246, 7)) && has(r, mov(247, 8)));   // the LOD from Ra+3, the offsets from Rb
    }
    // (fix/shadowq) The other forms of TotK's census (every TEX with a depth compare and every list of five values in
    // the game's 27,962 stages, docs/totk/branch-shadowq.md). Five values come only with bit 60 clear, and keep their
    // coordinates in Ra there: CUBE_ARRAY.LL (layer, x, y, z | LOD), 116 uses
    {
        const auto r = lower(tex(4, 8, 7, false, false, 3));
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 6)) && has(r, mov(253, 7)));
        CHECK(has(r, mov(246, 8)));   // the LOD from Rb
    }
    // TEX.LZ.DC.ARRAY_2D with bit 60 set (341 uses): four values, (layer, x | y, reference)
    {
        Instruction i = tex(4, 8, 5, false, true, 1);
        i.words[1] |= 1u << 28;
        const auto r = lower(i);
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 8)));
        CHECK(has(r, mov(246, 9)));   // the reference from Rb+1
    }
    // TEX.DC.CUBE with bit 60 set (44 uses): four values, (x, y | z, reference)
    {
        Instruction i = tex(4, 8, 3, false, true, 0);
        i.words[1] |= 1u << 28;
        const auto r = lower(i);
        CHECK(r);
        CHECK(has(r, mov(250, 4)) && has(r, mov(251, 5)) && has(r, mov(252, 8)));
        CHECK(has(r, mov(246, 9)));
    }
    std::printf("PASS: TEX.LL.DC.ARRAY_2D reads its LOD and reference from Rb\n");
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default=shutil.which("clang++") and "clang++" or "g++")
    a = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="lower-tex-ll-dc-") as tmp:
        cpp = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture"
        cpp.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-O1", "-Wno-everything" if "clang" in a.cxx else "-w",
                        "-I" + str(ROOT / "gpu" / "vk" / "eden"), "-I" + str(ROOT / "gpu" / "vk" / "compat"),
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
