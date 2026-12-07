// Game-free regression for the Ampere -> Maxwell lowering of a wide local load (LDL, 0x983) whose address register is one
// of its destinations (lower_to_maxwell.h). The lowering splits LDL.64 and LDL.128 into 32-bit loads, one a register:
// LDL.64 R8, [R8] became LDL R8, [R8]; LDL R9, [R8 + 4], and the second load took its address from the word the first had
// just loaded. TotK's object pick (the passes that reduce the screen's pick-record addresses, programs b71d1329e133f13c
// and 749bbb4374cd9bf3, and Ultrahand's candidate list, 713432e014cd6063) keeps 64-bit addresses in local memory and
// loads them that way: the low half was lost, every pick was the heap's first byte or none, and Ultrahand never found
// an object (issue #5) while the Purah Pad camera crashed or recognised nothing (issue #4).
// Checks: each destination register is loaded once, from its own word (offset + 4 per register), and no lowered load
// reads its address register after an earlier load of the same instruction wrote it.
//   clang++ -std=c++20 -I gpu/vk/eden -I gpu/vk/compat gpu/vk/tests/ldl_alias_test.cpp -o ldl_alias_test
#include <cstdio>
#include <set>
#include <vector>

#include "shader_recompiler/frontend/ampere/lower_to_maxwell.h"

namespace {
using Shader::Ampere::Instruction;

// LDL Rd, [Ra + offset] of 32 << (size - 4) bits
bool check(u32 dest, u32 address, u32 size, u32 offset) {
    using namespace Shader::Ampere;
    const Instruction program[] = {
        {{0x00007983 | (dest << 16) | (address << 24), offset << 8, 0x00100000U | (size << 9), 0x000fe200}},
        {{0x0000794d, 0, 0x03800000, 0x000fea00}},  // EXIT
    };
    const auto lowered = LowerToMaxwell(program);
    if (!lowered) {
        std::fprintf(stderr, "  LDL R%u, [R%u + %#x] (%u-bit) not lowered: %.*s\n", dest, address, offset, 32U << (size - 4),
                     static_cast<int>(lowered.error.size()), lowered.error.data());
        return false;
    }
    const u32 words = 1U << (size - 4);
    std::set<u32> written, loaded;
    bool ok = true;
    for (u32 i = lowered.source_instruction_offsets[0]; i < lowered.source_instruction_offsets[1]; ++i) {
        const u64 w = lowered.instructions[i];
        if ((w >> 48) == 0xefe0) continue;   // (a register map prefix)
        if ((w >> 52) != 0xef4) {
            std::fprintf(stderr, "  LDL R%u, [R%u]: an instruction other than a load: %016llx\n", dest, address,
                         static_cast<unsigned long long>(w));
            ok = false;
            continue;
        }
        const u32 rd = static_cast<u32>(w & 0xff), ra = static_cast<u32>((w >> 8) & 0xff);
        const u32 at = static_cast<u32>((w >> 20) & 0xffffff);
        if (ra != address) ok = false, std::fprintf(stderr, "  LDL R%u, [R%u]: a load addressed by R%u\n", dest, address, ra);
        if (written.count(ra)) {
            std::fprintf(stderr, "  LDL R%u, [R%u] (%u-bit): R%u read as the address after a load wrote it\n", dest, address,
                         32U << (size - 4), ra);
            ok = false;
        }
        if (rd < dest || rd >= dest + words || at != offset + 4 * (rd - dest) || !loaded.insert(rd).second) {
            std::fprintf(stderr, "  LDL R%u, [R%u]: R%u loaded from +%#x\n", dest, address, rd, at);
            ok = false;
        }
        written.insert(rd);
    }
    if (loaded.size() != words) ok = false, std::fprintf(stderr, "  LDL R%u, [R%u]: %zu of %u words loaded\n", dest, address,
                                                         loaded.size(), words);
    return ok;
}
}  // namespace

int main() {
    int failures = 0;
    struct Case { u32 dest, address, size, offset; };
    const Case cases[] = {
        {8, 8, 5, 0},      // LDL.64 R8, [R8]: the pick's own form
        {8, 9, 5, 0x10},   // LDL.64 R8, [R9 + 0x10]
        {8, 8, 6, 0},      // LDL.128 R8, [R8]
        {8, 9, 6, 0x20},   // LDL.128 R8, [R9 + 0x20]
        {8, 11, 6, 0},     // LDL.128 R8, [R11]
        {8, 12, 6, 0},     // LDL.128 R8, [R12]: no overlap, in order
        {8, 2, 5, 4},      // LDL.64 R8, [R2 + 4]: no overlap
        {8, 8, 4, 0},      // LDL R8, [R8]: one word
    };
    for (const Case& c : cases)
        if (!check(c.dest, c.address, c.size, c.offset)) failures++;
    std::printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
