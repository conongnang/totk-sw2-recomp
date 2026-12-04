"""The Ampere -> Maxwell lowering takes the SM86 instructions that kept 261 of TotK's NVN 2 programs from translating.

TotK's material, cave and tree vertex programs widen values to F64 and compute with them (F2F.F64.F32, DMUL, DADD,
DFMA, F2F.F32.F64: native ops 0x310, 0x228/0xa28, 0x229/0x629, 0x22b/0x62b/0xa2b), some take SGXT with the width in a
register (0x21a) and LEA with a constant base and no carry out (0xa11); 34 fragment programs vote with VOTEU under a
uniform predicate guard (0x886, "@!UP4 VOTEU.ANY UP2, P0"), two of those then fetch R and B with TLD (mask 5), and
14 fragment programs branch with a BRA whose bit 32 is set (a hint under the offset, which made the target misaligned:
the capture cut the program there and it had no EXIT). Each was refused, so their draws were skipped (Zelda's
torch in the opening among them). The instructions here are hand-encoded from the fields; each checks the Maxwell
words the lowering emits, and that the modes it does not take are still refused.
python -I -B tests/test_lower_totk_sm86_ops.py [--cxx clang++]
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
#include <vector>
#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"
#include "shader_recompiler/frontend/ampere/program_capture.h"
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL:%d %s\n", __LINE__, #x); std::exit(1); } } while (0)
using Shader::Ampere::Instruction;
using u64 = uint64_t;
static Instruction insn(uint32_t a, uint32_t b, uint32_t c, uint32_t d = 0) { Instruction i{}; i.words[0] = a; i.words[1] = b; i.words[2] = c; i.words[3] = d; return i; }
static const Instruction exit_insn = insn(0x0000794d, 0, 0x03800000, 0x000fea00);   // EXIT
static Shader::Ampere::LoweredProgram lower(Instruction i) { return Shader::Ampere::LowerToMaxwell(std::vector<Instruction>{i, exit_insn}); }
static constexpr u64 PT = 7ULL << 16;
// an ALU word's fields: opcode (bits 12-15 the guard predicate, 7 = PT), Rd, Ra, Rb at 32, the third word
static Instruction alu(uint32_t op, uint32_t d, uint32_t a, uint32_t w1, uint32_t w2, uint32_t guard = 7) {
    return insn(op | (guard << 12) | (d << 16) | (a << 24), w1, w2);
}
// a constant operand's bits 38-58: offset (bytes) and bank
static uint32_t cb(uint32_t bank, uint32_t offset) { return (offset << 6) | (bank << 22); }
static u64 mcb(uint32_t bank, uint32_t offset) { return (u64{offset / 4} << 20) | (u64{bank} << 34); }
// LOP3's table applied to one bit of each input
static bool lut_bit(u64 lut, bool a, bool b, bool c) { return (lut >> ((a ? 4 : 0) | (b ? 2 : 0) | (c ? 1 : 0))) & 1; }
int main() {
    // ---- F2F with a 64-bit side (0x310): sizes at 75-76 (destination) and 84-85 (source), 2 = F32, 3 = F64
    {   // F2F.F64.F32 R4, R6
        const auto r = lower(alu(0x310, 4, 0, 6, (3U << 11) | (2U << 20)));
        CHECK(r && r.instructions.size() == 2);
        CHECK(r.instructions[0] == (0x5ca8000000000000ULL | PT | 4 | (3ULL << 8) | (2ULL << 10) | (6ULL << 20)));
    }
    {   // F2F.F32.F64.RZ R5, R8 (rounding 3 at 78-79 -> Maxwell 39-40), -R8 (63 -> 45)
        const auto r = lower(alu(0x310, 5, 0, 8 | 0x80000000U, (2U << 11) | (3U << 20) | (3U << 14)));
        CHECK(r);
        CHECK(r.instructions[0] == (0x5ca8000000000000ULL | PT | 5 | (2ULL << 8) | (3ULL << 10) | (8ULL << 20) |
                                    (3ULL << 39) | (1ULL << 45)));
    }
    CHECK(!lower(alu(0x310, 5, 0, 6, (3U << 11) | (2U << 20))));    // an F64 result in an odd register
    CHECK(!lower(alu(0x310, 4, 0, 7, (2U << 11) | (3U << 20))));    // an F64 source in an odd register
    CHECK(!lower(alu(0x310, 4, 0, 6, (3U << 11) | (3U << 20))));    // F64 to F64 (a rounding, not taken)
    CHECK(!lower(alu(0x310, 4, 0, 6, (3U << 11) | (2U << 20) | (1U << 16))));   // another mode bit (80)

    // ---- SGXT Rd, Ra, Rb (0x21a): IMNMX.U32 R250 = min(Rb, 32), SHL R250 <<= 8, BFE Rd, Ra, R250
    {
        const auto r = lower(alu(0x21a, 28, 9, 30, 0));
        CHECK(r && r.instructions.size() == 4);
        CHECK(r.instructions[0] == (0x3820000000000000ULL | PT | 250 | (30ULL << 8) | (32ULL << 20) | (7ULL << 39)));
        CHECK(r.instructions[1] == (0x3848000000000000ULL | PT | 250 | (250ULL << 8) | (8ULL << 20)));
        CHECK(r.instructions[2] == (0x5c00000000000000ULL | PT | 28 | (9ULL << 8) | (250ULL << 20)));
    }
    {   // signed (bit 73 -> BFE's 48)
        const auto r = lower(alu(0x21a, 3, 4, 5, 0x200));
        CHECK(r && r.instructions[2] == (0x5c00000000000000ULL | PT | 3 | (4ULL << 8) | (250ULL << 20) | (1ULL << 48)));
    }
    CHECK(!lower(alu(0x21a, 3, 4, 5, 0x400)));   // another mode bit

    // ---- LEA Rd, Ra, c[][], s with no carry out (0xa11, bits 81-83 PT): the constant to R251, ISCADD alone
    const uint32_t no_carry = 0xffU | (3U << 11) | (7U << 17) | (0xfU << 23);   // RZ high, shift 3, carry PT, !PT in
    {
        const auto r = lower(alu(0xa11, 0, 2, cb(16, 0x10), no_carry));
        CHECK(r && r.instructions.size() == 3);
        CHECK(r.instructions[0] == (0x4c98000000000000ULL | PT | 251 | (15ULL << 39) | mcb(16, 0x10)));
        CHECK(r.instructions[1] == (0x5c18000000000000ULL | PT | 0 | (2ULL << 8) | (251ULL << 20) | (3ULL << 39)));
    }
    {   // with a carry out (P1): the unsigned compare that makes it follows, as before
        const auto r = lower(alu(0xa11, 0, 2, cb(16, 0x10), (no_carry & ~(7U << 17)) | (1U << 17)));
        CHECK(r && r.instructions.size() == 4 && (r.instructions[2] >> 52) == 0x5b6);
    }
    CHECK(!lower(alu(0xa11, 0, 2, cb(16, 0x10), no_carry | (1U << 10))));   // .X (74): not this form

    // ---- VOTEU under a uniform guard (0x886): @!UP4 VOTEU.ANY UP2, P0 (URZ)
    {
        const auto r = lower(alu(0x886, 63, 0, 0, (1U << 8) | (2U << 17) | (0U << 23), 0xc));
        CHECK(r && r.instructions.size() == 8);
        const u64 mask = 1ULL << 4;   // UP2 is computed in P4 (6 - 2)
        CHECK(r.instructions[0] == (0x38e8000000070000ULL | 253 | (255ULL << 8) | (mask << 20)));   // save P4
        CHECK(r.instructions[1] == (0x50d8000000070000ULL | 255 | (0ULL << 39) | (4ULL << 45) | (1ULL << 48)));
        CHECK(r.instructions[2] == (0x38e8000000070000ULL | 252 | (239ULL << 8) | (mask << 20)));   // R239, the vote in bit 4
        CHECK(r.instructions[3] == (0x38f0000000070000ULL | (253ULL << 8) | (mask << 20)));       // P4 back
        CHECK(r.instructions[4] == (0x3800000000070000ULL | 251 | (239ULL << 8) | (u64{2 | 256} << 20)));   // UP4: bit 2
        CHECK(r.instructions[5] == (0x5c10000000070000ULL | 251 | (255ULL << 8) | (251ULL << 20) | (1ULL << 48)));
        const u64 lop3 = r.instructions[6];
        CHECK((lop3 & ~(0xffULL << 28)) == (0x5be7000000070000ULL | 239 | (239ULL << 8) | (251ULL << 20) | (252ULL << 39)));
        // the table: R239 = guard false (R251 = 0, !UP4 holds) ? the merged copy : R239 as it was
        const u64 lut = (lop3 >> 28) & 0xff;
        for (int a = 0; a < 2; ++a) for (int c = 0; c < 2; ++c) {
            CHECK(lut_bit(lut, a, false, c) == bool(c));   // UP4 false: !UP4 holds, the vote is taken
            CHECK(lut_bit(lut, a, true, c) == bool(a));    // UP4 true: UP2 kept
        }
    }
    {   // @UP0 VOTEU.ALL UR3, P1 with no predicate output: the ballot in R250 picked into UR3 (R219)
        const auto r = lower(alu(0x886, 3, 0, 0, (0U << 8) | (7U << 17) | (1U << 23), 0x0));
        CHECK(r && r.instructions.size() == 5);
        CHECK(r.instructions[0] == (0x50d8000000070000ULL | 250 | (1ULL << 39) | (7ULL << 45)));
        CHECK(r.instructions[1] == (0x3800000000070000ULL | 251 | (239ULL << 8) | (u64{6 | 256} << 20)));
        const u64 lop3 = r.instructions[3], lut = (lop3 >> 28) & 0xff;
        CHECK((lop3 & ~(0xffULL << 28)) == (0x5be7000000070000ULL | 219 | (219ULL << 8) | (251ULL << 20) | (250ULL << 39)));
        for (int a = 0; a < 2; ++a) for (int c = 0; c < 2; ++c) {
            CHECK(lut_bit(lut, a, true, c) == bool(c));    // UP0 true: the ballot
            CHECK(lut_bit(lut, a, false, c) == bool(a));   // UP0 false: UR3 kept
        }
    }
    {   // unguarded, as before: save, vote into P(6-n), merge into R239, restore
        const auto r = lower(alu(0x886, 63, 0, 0, (1U << 8) | (2U << 17)));
        CHECK(r && r.instructions.size() == 5 && r.instructions[1] == (0x50d8000000070000ULL | 255 | (4ULL << 45) | (1ULL << 48)));
    }

    // ---- DMUL, DADD, DFMA: register pairs and 64-bit constants
    {   // DMUL R4, R10, R10
        const auto r = lower(alu(0x228, 4, 10, 10, 0));
        CHECK(r && r.instructions.size() == 2 && r.instructions[0] == (0x5c80000000000000ULL | PT | 4 | (10ULL << 8) | (10ULL << 20)));
    }
    {   // DMUL.RM R38, R38, c[1][0x0]
        const auto r = lower(alu(0xa28, 38, 38, cb(1, 0), 1U << 14));
        CHECK(r && r.instructions[0] == (0x4c80000000000000ULL | PT | 38 | (38ULL << 8) | mcb(1, 0) | (1ULL << 39)));
    }
    {   // DADD R20, R20, R18 (the c slot at 64; the b slot unused)
        const auto r = lower(alu(0x229, 20, 20, 0, 18));
        CHECK(r && r.instructions[0] == (0x5c70000000000000ULL | PT | 20 | (20ULL << 8) | (18ULL << 20)));
    }
    {   // DADD R40, R24, c[1][0x18]
        const auto r = lower(alu(0x629, 40, 24, cb(1, 0x18), 0));
        CHECK(r && r.instructions[0] == (0x4c70000000000000ULL | PT | 40 | (24ULL << 8) | mcb(1, 0x18)));
    }
    {   // DFMA R22, R12, R8, R10
        const auto r = lower(alu(0x22b, 22, 12, 8, 10));
        CHECK(r && r.instructions[0] == (0x5b70000000000000ULL | PT | 22 | (12ULL << 8) | (8ULL << 20) | (10ULL << 39)));
    }
    {   // DFMA R4, R60, R4, c[1][0x8] (form 3: Rb at 64, the constant as c)
        const auto r = lower(alu(0x62b, 4, 60, cb(1, 8), 4));
        CHECK(r && r.instructions[0] == (0x5370000000000000ULL | PT | 4 | (60ULL << 8) | mcb(1, 8) | (4ULL << 39)));
    }
    {   // DFMA.RP R24, R60, c[1][0x8], R38 (form 5: the constant as b, Rc at 64)
        const auto r = lower(alu(0xa2b, 24, 60, cb(1, 8), 38 | (2U << 14)));
        CHECK(r && r.instructions[0] == (0x4b70000000000000ULL | PT | 24 | (60ULL << 8) | mcb(1, 8) | (38ULL << 39) |
                                         (2ULL << 50)));
    }
    CHECK(!lower(alu(0x228, 5, 10, 10, 0)));              // an odd destination
    CHECK(!lower(alu(0x229, 20, 21, 0, 18)));             // an odd source
    CHECK(!lower(alu(0x229, 20, 20, 0, 18 | (1U << 8))));   // a negated source (72): not taken
    CHECK(!lower(alu(0x629, 40, 24, cb(1, 0x1c), 0)));    // a 64-bit constant at an offset not 8-aligned

    // ---- TLD.LZ 2D of R and B (mask 5) or G and B (6) into R14, R15: TLDS R, G, B (two-register form, B in R250)
    const auto tld = [](uint32_t mask) {   // TLD.SCR.LZ 2D R14, R28, R30, handle 0x28 in binding 2, .NODEP
        return insn(0x00007b66 | (14U << 16) | (28U << 24), 30U | (0x28U << 8) | (2U << 22) | (1U << 28) | (1U << 29),
                    0xffU | (mask << 8) | (7U << 17) | (1U << 20) | (1U << 23) | (1U << 26));
    };
    const u64 tlds = 0xda00000000000000ULL | PT | 14 | (28ULL << 8) | (30ULL << 20) | (250ULL << 28) | (0x28ULL << 36) |
                     (1ULL << 49) | (0ULL << 50) | (2ULL << 53);
    const auto mov = [](uint32_t d, uint32_t s) { return 0x5c98000000000000ULL | PT | d | (15ULL << 39) | (u64{s} << 20); };
    {
        const auto r = lower(tld(5));
        CHECK(r && r.instructions.size() == 3);
        CHECK(r.instructions[0] == tlds && r.instructions[1] == mov(15, 250));
    }
    {
        const auto r = lower(tld(6));
        CHECK(r && r.instructions.size() == 4);
        CHECK(r.instructions[0] == tlds && r.instructions[1] == mov(14, 15) && r.instructions[2] == mov(15, 250));
    }
    {   // R and G (mask 3) keep the one-register form (swizzle 4, Rb at 28 RZ)
        const auto r = lower(tld(3));
        CHECK(r && r.instructions.size() == 2 && ((r.instructions[0] >> 28) & 0xff) == 255 && ((r.instructions[0] >> 50) & 7) == 4);
    }

    // ---- @P0 BRA with bit 32 set (a hint, no part of the offset): to the EXIT two instructions on
    {
        const Instruction bra = insn(0x00000947, 0x10 | 1, 0x03800000, 0x000fea00);
        const std::vector<Instruction> code{bra, alu(0x802, 0, 0, 0x3f800000, 0xf00), exit_insn};
        const auto r = Shader::Ampere::LowerToMaxwell(code);
        CHECK(r && r.instructions.size() == 3);
        CHECK(r.instructions[0] == (0xe24000000000000fULL | (0ULL << 16) | (0x10ULL << 20)));
        Shader::Ampere::ProgramCaptureState capture;   // and the capture reads on past it, to the EXIT
        CHECK(capture.Observe(code[0], 0) == Shader::Ampere::ProgramCaptureState::Result::Continue);
        CHECK(capture.Observe(code[1], 1) == Shader::Ampere::ProgramCaptureState::Result::Continue);
        CHECK(capture.Observe(code[2], 2) == Shader::Ampere::ProgramCaptureState::Result::Complete);
        // a target that is not a whole instruction (bit 34) is still no branch of the program
        Shader::Ampere::ProgramCaptureState other;
        CHECK(other.Observe(insn(0x00000947, 0x10 | 4, 0x03800000), 0) == Shader::Ampere::ProgramCaptureState::Result::InvalidTarget);
    }
    std::printf("PASS: F2F.F64, DMUL/DADD/DFMA, SGXT by a register, LEA without a carry, guarded VOTEU, TLD of R and B and a hinted BRA lower\n");
}
'''


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--cxx", default=shutil.which("clang++") and "clang++" or "g++")
    a = p.parse_args()
    with tempfile.TemporaryDirectory(prefix="lower-totk-sm86-") as tmp:
        cpp = Path(tmp) / "fixture.cpp"
        exe = Path(tmp) / "fixture"
        cpp.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([a.cxx, "-std=c++20", "-O1", "-Wno-everything" if "clang" in a.cxx else "-w",
                        "-I" + str(ROOT / "gpu" / "vk" / "eden"), "-I" + str(ROOT / "gpu" / "vk" / "compat"),
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
