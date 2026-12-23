"""The Ampere lowering's IADD3 with a third source or two negated ones: the sum is the native one.

IADD3 Rd, Ra, -1, Rc gave Ra + 1 + Rc (bit 63 is the immediate's own sign, not a negation), and IADD3 Rd, -Ra, -Rb, Rc
came out as Maxwell's IADD.PO (its two negation bits together are a plus one).
Runs the lowered words of authored instructions. No game, GPU or SDK.
python -I -B tests/test_lower_iadd3_signs.py [--cxx clang++]
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

RUN_ALL_ARGS = ["--cxx", "{cxx}"]

ROOT = Path(__file__).resolve().parents[1]

FIXTURE = r'''
#include <array>
#include <cstdio>
#include <cstdlib>
#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"

using Shader::Ampere::Instruction;
using Shader::Ampere::LowerToMaxwell;

// The value the lowered words leave in Rd (R7), with R1 = 100, R2 = 30, R3 = 5.
static uint32_t run(const Instruction& add) {
    const Instruction exit{{0x0000794d, 0, 0x03800000, 0x000fea00}};
    const auto lowered = LowerToMaxwell(std::array{add, exit});
    if (!lowered || lowered.source_instruction_offsets.size() != 2) std::abort();
    std::array<uint32_t, 256> regs{};
    regs[1] = 100; regs[2] = 30; regs[3] = 5;
    for (uint32_t i = lowered.source_instruction_offsets[0]; i < lowered.source_instruction_offsets[1]; ++i) {
        const uint64_t word = lowered.instructions[i];
        const uint32_t dst = word & 0xff, a = regs[(word >> 8) & 0xff], b = regs[(word >> 20) & 0xff];
        const uint32_t imm = static_cast<uint32_t>(word >> 20);
        uint32_t value = 0;
        if ((word >> 51) == (0x5c10ULL >> 3)) {   // IADD: 48 -b, 49 -a, both .PO
            const uint32_t negate = (word >> 48) & 3;
            if (negate == 3) { std::fputs("IADD.PO\n", stderr); return ~0U; }
            value = (negate & 2 ? 0U - a : a) + (negate & 1 ? 0U - b : b);
        } else if ((word >> 56) == 0x01) {        // MOV32I
            value = imm;
        } else if ((word >> 57) == (0x1cULL >> 1)) {   // IADD32I: 56 -a
            value = (word >> 56 & 1 ? 0U - a : a) + imm;
        } else {
            std::abort();
        }
        if (dst != 255) regs[dst] = value;
    }
    return regs[7];
}

int main() {
    // IADD3 R7, [-]R1, [-]b, [-]Rc: no carries (bits 77-79, 81-83, 84-86 and 87-89 PT, 80 and 90 set)
    const auto w2 = [](uint32_t c, bool na, bool nc) {
        return 0x07ffe000U | c | (uint32_t{na} << 8) | (uint32_t{nc} << 11);
    };
    const auto reg = [&](bool na, bool nb, uint32_t c, bool nc) {
        return Instruction{{0x01077210, 2U | (uint32_t{nb} << 31), w2(c, na, nc), 0}};
    };
    const auto immediate = [&](uint32_t value, bool na, uint32_t c, bool nc) {
        return Instruction{{0x01077810, value, w2(c, na, nc), 0}};
    };
    struct Case { const char* name; Instruction insn; int want; };
    const Case cases[] = {
        {"R1 + R2 + R3", reg(false, false, 3, false), 135},
        {"R1 - R2 + R3", reg(false, true, 3, false), 75},
        {"-R1 - R2 + R3", reg(true, true, 3, false), -125},
        {"-R1 - R2 - R3", reg(true, true, 3, true), -135},
        {"-R1 - R2", reg(true, true, 255, false), -130},
        {"R1 + 7 + R3", immediate(7, false, 3, false), 112},
        {"R1 + -1 + R3", immediate(0xffffffffU, false, 3, false), 104},
        {"-R1 + -1 + R3", immediate(0xffffffffU, true, 3, false), -96},
        {"R1 + -1", immediate(0xffffffffU, false, 255, false), 99},
    };
    int failures = 0;
    for (const Case& c : cases) {
        const uint32_t got = run(c.insn);
        if (got != static_cast<uint32_t>(c.want)) {
            std::fprintf(stderr, "IADD3 %s: %d, expected %d\n", c.name, static_cast<int>(got), c.want);
            ++failures;
        }
    }
    if (failures) return 1;
    std::puts("PASS: IADD3's negations and negative immediates");
}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default=os.environ.get("CXX") or shutil.which("clang++") or "g++")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="lower-iadd3-") as tmp:
        source = Path(tmp) / "fixture.cpp"
        binary = Path(tmp) / "fixture.exe"
        source.write_text(FIXTURE, encoding="utf-8")
        subprocess.run([args.cxx, "-std=c++20", "-O1", "-w",
                        "-I" + str(ROOT / "gpu/vk/eden"), "-I" + str(ROOT / "gpu/vk/compat"),
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
